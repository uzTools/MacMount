# VERIFIED

What has actually been run, and where. Gaps are visible as empty cells
rather than as prose somebody has to remember to update.

This document says what the **status** is. `OPEN_ITEMS.md` says what to
**do** about it, and does not repeat the table. `PROGRESS.md` says what
each milestone delivered.

Nothing may be marked run here that has not been run.

---

## Tiers

| tier | what it is | what only it can catch |
|---|---|---|
| **host** | x86-64, `make test`, plus ASan + UBSan + alignment sanitizer and a 32-bit build in `ci.sh` | reads past a buffer; misaligned access the 68000 would fault on |
| **qemu** | m68k-linux under `qemu-m68k`, `make m68ktest` | big-endian and 32-bit `long` under real target codegen |
| **link** | Retro68 cross build, `make m68k` | absolute addresses in a DRVR, A5-addressed data, an outside dependency |
| **Plus 4M** | System 6.0.8, Macintosh Plus, 4 MB, Mini vMac | anything involving the real OS |
| **Plus 1M** | the same at 1 MB — the floor target `CLAUDE.md` names | running out of memory |
| **Sys 7** | System 7.0.1, the same Macintosh Plus, 4 MB, Mini vMac | anything the operating system decides rather than the machine |
| **Sys 7.5** | System 7.5.3, the same Macintosh Plus again, 4 MB, Mini vMac | the top of what this machine will run, with the machine held still |
| **OS 8.1** | Mac OS 8.1, an emulated **Quadra 650** (68040), 64 MB, Basilisk II | anything that is the machine rather than the system — and two major versions of drift at once |
| **OS 9.2.2** | Mac OS 9.2.2, an emulated **Power Macintosh G4**, 512 MB, QEMU `mac99` | our 68K code under somebody else's 68K emulator, the Appearance Manager, a File Manager with no readable file control blocks, a partitioned disk, and a host driver that really does return asynchronously |
| **panel** | either System, the same Macintosh Plus, booted with the **Finder** and driven by the mouse — System 6 at the 1 MB floor, System 7 at 4 MB | anything about being used: what the Finder does, what a click does, what is on the screen |
| **panel 8.1** | Mac OS 8.1 on the Quadra, with the Finder, driven by the mouse | the same, two major versions up — and it is the only tier above the Plus that can press a button |

`ci.sh` runs host, qemu and link. The Mac tiers are `make macprobe`,
`make maccdev`, `make macos8` and `make macos9`, and are **not** in
`ci.sh`: they need an emulator, a ROM and a System image, none of which
can be committed.

**Three emulators, and the split is not arbitrary.** Mini vMac is a
Macintosh Plus and stops at System 7.5.5, so everything at and above
Mac OS 8 needs another machine as well as another system; Mac OS 9.2.2 is
PowerPC and needs a third. What that costs is that the tiers above the
Plus **cannot stand in for it**: a Quadra is a 68040 with an MMU, an FPU
and no address error on a misaligned word, and the G4 is not a 68000 at
all. Every claim about alignment and about the 1 MB floor comes from the
Plus and only from the Plus. What the new tiers buy is the other axis —
that nothing is selected by system version or by machine, which was a
design claim and is now four systems and three machines.

The panel tier is the only one with a Finder on the machine, and that is
what it is for. Every other tier runs as the boot shell with no desktop,
which is the right shape for questions about the map and no shape at all
for a control panel: what a panel is for is being clicked on, and what it
has to produce is a volume on somebody's desktop. Everything in the table
below that says "the Finder" was invisible until this tier existed.

The Sys 7 and Sys 7.5 tiers are the same emulated Macintosh Plus as the
others — same 68000, same 128K ROM — with only the System changed, which
is what makes a difference between the columns mean something. They run at
4 MB because System 7 will not boot in 1 MB; the floor target is
unaffected and the System 6 runs still happen there.

The 7.5 tier is **7.5.3**, not the 7.5.5 `OPEN_ITEMS.md` used to name.
7.5.5 ships as an updater to be run on a booted machine; what this tier
wants is a disk that already boots. The difference is a patch level and
the number is written as it is rather than rounded up.

**Its image is fetched by `tools/vmac/setup.sh` like everything else**,
by URL and SHA-256, and it is the same bytes every 7.5.3 result here was
measured on — found by their checksum rather than by looking for
something plausible. For a while it was not: the file sat in `vmac/` with
nothing recording where it came from, and this was the one tier a clean
checkout could not reproduce.

What matters about *which* 7.5.3 it is: this one carries Apple's CD-ROM
stack in its Extensions folder — Apple CD-ROM, Foreign File Access, High
Sierra File Access, ISO 9660 File Access — which is why `--stock-extfs`
mounts an ISO here and answers `-58` on 7.0.1. A different 7.5.3 might
not, and that run is the one that would say so.

## Code

| | host | qemu | link | Plus |
|---|---|---|---|---|
| detection, all in-scope formats | ✓ | ✓ | ✓ | see below |
| a MacBinary wrapper, and every other fixture refusing to be one | ✓ | ✓ | ✓ | ✓ |
| 2448-byte sectors, found from where the next sync pattern falls | ✓ | ✓ | ✓ | ✓ |
| 524-byte tagged sectors, both tag orders | ✓ | ✓ | ✓ | ✓ tag-first |
| cue sheets: several `FILE`s, track lengths, pregaps | ✓ | ✓ | ✓ | ✓ |
| a picked file recognised as cue text, by content | ✓ | ✓ | ✓ | ✓ |
| the image the sheet names, opened and mounted | — | — | ✓ | ✓ |
| a data track that does not start at byte 0 of the file | ✓ | ✓ | ✓ | ✓ |
| a volume that ends before the file does | ✓ | ✓ | ✓ | ✓ |
| a sheet refused because the volume does not fit its window | ✓ | ✓ | ✓ | · |
| the volume read back byte for byte against the unwrapped image | ✓ | ✓ | ✓ | see below |
| a refusal that names the format | ✓ | ✓ | ✓ | ✓ DART |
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
| Apple's File Access modules, installed by the panel | — | — | ✓ | ✓ |
| the log ring, written | ✓ | ✓ | ✓ | ✓ |
| the log ring, read back through a Status call | — | — | ✓ | ✓ |
| the log ring, read out of a driver too busy to answer | — | — | ✓ | ✓ |
| choosing which lines of a wrapped log to show | ✓ | ✓ | ✓ | · |
| the size an image is described as | ✓ | ✓ | ✓ | ✓ |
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
| `cd_mixed_2352.cue` → the `.bin` it names | 46/46, 1M | `-57` | — |
| `cd_mode1_2448.bin` — Mode 1 + subchannel | 46/46, 1M | see extfs | — |
| `iso_basic.iso` — raw ISO 9660 | 46/46, 1M | `-57` | — |
| `mfs_400k.img` — MFS | 62/62, 1M | ✓ 1M | ✓ |

The two new containers are read the same way as everything above and
their numbers say the same thing, but what makes them a result is the
byte comparison rather than the block count: a wrapper accepted where
there is none, or a tag offset off by twelve, produces a volume that
mounts and is wrong. `test_detect_geometry` on the host reads the whole
volume through the map and compares it with the image the fixture was
made from — and was mutation-tested, forcing 2352 for the 2448 track and
swapping the tag order, both of which turned it red. The Macintosh rows
here say the same map works on the machine.

And on a volume whose free space was deliberately broken into 128 KB holes,
so the file lands in more runs than a file control block can hold:

### System 7.0.1, same machine

| image | runs | seams | mounts | file read back |
|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | 0 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7 | 6/6 | ✓ 4M | ✓ |
| `mfs_400k.img` — MFS | 1 | 0 | ✓ 4M | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | 0 | `-58` | — |
| the same, with Foreign File Access installed | 1 | 0 | ✓ 4M | ✓ |

The virtual-volume layer being identical from System 6 to 9.2.2 was a
design claim in `CLAUDE.md` and is now a result for one system above the
floor: the driver opens, the drive queue entry is accepted, the extents
overflow B-tree is walked, seams inside blocks are read correctly, and the
File Manager reads a file back — with no code path selected by system
version anywhere, because there is none.

**Two things differ, and neither is the virtual-volume layer.** The
Deferred Task Manager exists under 7.0.1 and not under 6.0.8 on the same
hardware; and the external file system hook's return value is propagated
by 7.0.1 and overridden by 6.0.8, which is why the ISO row says `-58` here
and `-57` there. Both are in `MACOS-NOTES.md`. Neither changes what
MacMount does, which is the point.

### System 7.5.3, same machine

The third System on one Macintosh Plus, and the last one it will run.
`make macprobe75`.

| image | runs | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7, 4 from the overflow tree | ✓ 4M | ✓ |
| `mfs_400k.img` — MFS | 1 | ✓ 4M | ✓ |
| `iso_basic.iso` — raw ISO 9660, MMProbe's stub in `ToExtFS` | 1 | `-58` | — |
| the same, **with nothing installed and the stub kept out** | 1 | **✓ 4M** | ✓ |
| the same, with Foreign File Access installed | 1 | ✓ 4M | ✓ |

Every one of the first three numbers is the System 7.0.1 row's number,
which is the result: nothing moved. The fragmented case walks the extents
overflow B-tree for four runs and all six of its seam blocks agree; the
MFS case asks the file system for `2 0 2 2 2 3 4 5 ... 16`, which is an
MDB, a block map, twelve directory blocks and then the file, and is what
says the mount is really MFS rather than merely a mount.

**The middle row is a correction, and it is the interesting one.** This
document used to have only the first and the third, and read them as
"stock 7.5.3 has nothing that can claim an ISO 9660 volume". That is not
what they said. This System image **already carries Apple's whole CD-ROM
stack** — `Apple CD-ROM`, `Audio CD Access`, `Foreign File Access`,
`High Sierra File Access` and `ISO 9660 File Access`, in
`System Folder:Extensions`, dated 1995 and 1996 — so the `-58` was
**MMProbe's own measuring stub in `ToExtFS`**, which declines every
volume, and not a missing extension.

`probe.py --stock-extfs` is what separates them: it keeps the stub out
and installs nothing, so the question becomes what the System already
has. On 7.5.3 the ISO mounts, is listed and is read back with nothing of
Apple's added by us. **And the same flag on 7.0.1 answers `-58`**, which
is what makes the 7.5.3 result mean something rather than being a flag
that always passes — that image has no such extensions, checked in its
catalog as well as on the screen.

`-58` is `extFSErr`; `MACOS-NOTES.md` has why 6.0.8 says `-57` instead.

The Deferred Task Manager is present here as it is under 7.0.1 and absent
under 6.0.8, on identical hardware. That is the only difference any of
these five runs found.

### Mac OS 8.1, on a Quadra 650

A different emulator and a different machine: Basilisk II, a 68040, 64 MB.
`make macos8`. **This tier cannot say anything about alignment or about
the floor** — see the note under Tiers.

| image | runs | mounts | file read back |
|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | ✓ | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7, 4 from the overflow tree | ✓ | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | ✓ | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 1 | ✓ | ✓ |
| `cd_mixed_2352.cue` → the `.bin` it names | 1 | ✓ | ✓ |
| `mfs_400k.img` — MFS | 1 | **`-58`** | — |

The same `.MacMount` DRVR, the same composed map, the same capture, with
no code selected by system or by machine — because there is none to
select. 62/62 blocks agree on the HFS rows and 46/46 on the ISO ones, and
the fragmented Disk Copy image agrees on all six of its seam blocks.

**And the last row is the one worth the tier.** MFS mounts on all three
Plus systems and does not mount here: `-58`, `extFSErr`, nothing will
claim the volume. Apple removed MFS writing in Mac OS 7.6.1 and MFS
altogether in Mac OS 8.0, and no third-party module for a later system is
known to exist — so a machine running Mac OS 8.1 has nothing that can read
one. A Macintosh Plus stops at 7.5.5, which is inside the window, so this
costs the floor target nothing at all.

Nothing of ours is wrong with it and the probe says so in the same
photograph: `blocks compared 62`, `map agrees with the disk`. The map is
right, the driver serves it, and the system has nothing to read it with.
Run twice to be sure which of the two it was — once with MMProbe's own
measuring stub in `ToExtFS`, which declines every volume and could have
been the refusal, and once with `--extfs`, which keeps the stub out and
leaves Apple's Foreign File Access to answer. Same `-58` both times.

**And the panel now says it in words.** `tools/bii/panel.py --image
fixtures/mfs_400k.img`, by the mouse: the row reads `Test.img` /
`Raw image, MFS, 400K` with the locked tick set, Mount is pressed, and the
box says

    The system refused: error -58. Mac OS 8 removed MFS. System 7 or
    earlier reads it.

The number stays, because it is the diagnostic decision 14 wants on the
screen; what is new is the sentence after it, which is what tells this
`-58` apart from the `-58` an ISO gets on a machine with no translator.
`mm_mount_hint_text` writes both, and the pair — this error, this file
system — is what chooses which. `OPEN_ITEMS.md` §2.9.

**And it is worse than a refusal, measured with none of MacMount in it.**
The fixture was handed to Basilisk II as an ordinary disk, no driver of
ours installed: the Mac OS 8.1 Finder **bombed**, "error type 41". The
same boot with `hfs_800k.img` in its place mounted it as `Test Volume` on
the desktop. So Mac OS 8 does not decline an MFS volume politely; it goes
wrong on one, and MacMount's `-58` is the tidier of the two outcomes.
`MACOS-NOTES.md` has it.

This is the **first** thing any tier has found that MacMount does on one
system and cannot do on another, and it is not a divergence to fix — it
is a capability the platform removed. `CLAUDE.md` decision 12's line is
that a feature absent on a platform is a code path that never needs
testing there, and this is the shape of it.

Two other things differ from the Plus and neither is ours. **ISO 9660
needs nothing installed**: Mac OS 8.1 ships Foreign File Access and both
File Access modules in its own Extensions folder, where the Plus has to
have them scavenged out of Apple's CD-ROM drive software. And the host
disk's driver reference number is `-63` rather than the `-2`/`-5` Mini
vMac gives, which is reported and not reasoned from, exactly as it is
there.

The mixed-mode disc says "1 data, 2-3 audio, 0:02" and its volume is 92
blocks where the file is 742 KB — it still ends where the audio begins.

`fLock` behaves as decision 35 needs on every row: the bit is 0 before,
`PBHSetFLock` returns 0 with our read path already open, and the bit is 1
after.

### The control panel on Mac OS 8.1, by the mouse

`make macos8panel`.  The Quadra with the Finder in memory, the cdev in the
System Folder's Control Panels folder and a copy in Startup Items so the
Finder opens it. Every row below is a click landing where the DITL
rectangle says it should, which is stronger evidence about the layout than
a photograph: a click that hits is a coordinate confirmed.

| step | what the screen showed |
|---|---|
| the panel opens | Platinum chrome, one `DITL` at a third origin, Mount and Unmount disabled |
| Load Image… | Standard File, in the System Folder the cdev was launched from |
| Desktop, then MMTest | the test volume, listing `Test.img` |
| the image chosen | `Test.img`, `Raw image, HFS, 800K` |
| read-only | **ticked and disabled**, "Locked. Change it in the Finder's Get Info." |
| Mount | "Mounted read-only on drive 6.", `Test Volume` on the desktop |
| the volume opened | `1 item, 785K available`, `Read Me`, the padlock in the header |
| dragged to the Trash | Mac OS 8 **asks first** — see below — and then the volume goes |
| the panel, reactivated | back to `No image loaded.`, `Volume: (none)`, nothing enabled but Load |

**Those rows were from before the panel became a list**, and the harness
that produced them went stale with it: M52 moved every button in the
`DITL` and only `tools/vmac/panel.py` was brought along, so this tier
went on clicking the old coordinates. `tools/qemu/panel.py` had the same
stale table and the same silence — see the Mac OS 9 section below.

**The whole sequence has now run again against the list**, and both
teardown callers with it — decision 33's pair, which had not been
exercised here since M52:

| | |
|---|---|
| the panel opens | Platinum, the list empty, Unload/Mount/Locked disabled |
| Load Image…, the volume, the image | `Test.img`, `Raw image, HFS, 800K`, Locked **ticked** — the image is on the HFS test volume, so the lock takes |
| Mount | `Test Volume` on the desktop, the button retitled **Unmount**, Unload greyed |
| the volume opened | `1 item`, `Read Me` |
| **dragged to the Trash** | Mac OS 8 asks first, then the volume goes — and the panel, reactivated, keeps the row: `Test.img` still loaded, Unload live again, the button back to **Mount** |
| **the panel's own Unmount**, on `iso_basic.iso` | `Raw image, ISO 9660, 46K` mounted and then put away by the button; same end state, row kept |

That last pair is the point of running both: the Finder unmounting behind
the panel's back and the panel doing it itself end in the same place, and
the row surviving is `reconcile` doing what its comment says — *a loaded
row stays, because its image is still loaded and Mount will work again*. The click landed on the
explanatory text — disabled, and a disabled item reports nothing — so
every run since photographed a panel nobody had pressed and exited 0.
Nothing failed, because on this tier nothing can: the photographs are
the only check. Found by pointing it at an MFS image and getting an
empty panel where a refusal should have been; fixed by copying the
rectangles out of `mac/mm_cdev.r` again, and the run above is the first
on this tier since M52 that pressed anything.

So **the list has now been driven on Mac OS 8.1**: one row per image with
its type line under its name, the controls under the list acting on the
selected row, and Unload enabled beside a loaded image that is not
mounted.

And the same sequence with `iso_basic.iso` and the panel's own **Unmount**
button instead of the Trash: the volume comes up as `MACMOUNT TEST`, the
Finder lists `DATA.BIN` and `README.TXT`, and Unmount puts it away. ISO
9660 by clicking, on a stock Mac OS 8.1 with nothing installed — the Plus
needs Apple's translators scavenged out of CD-ROM drive software and this
machine ships them.

**Mac OS 8 asks before it puts a volume away.** "Do you really want to
remove the disk "Test Volume" from the desktop? It will reappear on the
desktop when the computer is restarted." Neither System 6 nor System 7
asks, so there is no equivalent of this in the Plus columns at all. The
second sentence is untrue of a virtual volume — there is no disk to
reappear — and it is the Finder's sentence, not ours.

**Two defects were found here and both are fixed**, which is what the tier
was for; `PROGRESS.md` M30 has them and why the Plus never showed either.
The short version is that it is not a platform difference: the state is on
the floor target too, in a frame the harness photographs every run, and
the System 6 sequence hides it by closing and reopening the panel — a
fresh cdev has nothing to be wrong about. Checked by rebuilding the old
panel and pointing it at System 6, which says "No image loaded." there as
well.

### Mac OS 9.2.2, on a Power Macintosh G4

QEMU's `mac99`, 512 MB, booting Apple's Mac OS 9.2.2 install CD, `via=cuda`
with an ADB mouse. `make macos9`.

| | |
|---|---|
| the control panel opens and draws | ✓ |
| MMProbe runs — 68K code, on PowerPC | ✓ |
| the panel driven by the mouse: Load Image, Standard File, an image chosen | ✓ |
| a hard disk Mac OS 9 mounts | ✓ — after Drive Setup writes it |
| **an image mounted, from a hard disk** | **✓** |
| **an image mounted, from a CD-ROM** | **✓** |
| **the panel mounts one by being clicked** | **✓** |
| the map agrees with the disk, 62 blocks each way | ✓ both |
| a file read back through the mounted volume | ✓ both |
| the image file's locked bit set (decision 35) | ✓ on the hard disk; `-44` on the CD, which is write-protected |
| an image on a **Mac OS Extended** host volume | **✓ mounted** — "Mounted read-only on drive 9" |
| **MMProbe against one**, both ways round | **✓** — mounted and read, `map agrees with the disk`, 62 blocks |
| **the panel's Unmount button puts the volume away** | **✓** |
| **the Finder puts it away, and the panel notices** | **✓** — Put Away, not the Trash; see below |

**It mounts on Mac OS 9**, and what it took was one thing. `FSFCBLen` is
4 there and 94 on every system below, so the file control block array
cannot be read — and the three descriptors it would have given were
copied out of the file's catalog record in the first place. The catalog
is read through the host disk's own driver, at offsets composed from the
master directory block, exactly as the extents overflow tree already was.
Decision 37; `PROGRESS.md` M36.

    extents from    1        (0 is the FCB array, 1 is the catalog)
    catalog is the source
    map agrees with the disk
    blocks compared 62
    RESULT: mounted and read

**Both ways the volume can arrive.** On a hard disk it is Apple's
`.ATADisk` serving a real Apple Partition Map that Drive Setup wrote; on
a CD-ROM it is `.AppleCD` and there is no partition map at all. Same
report from both, which is what says the mount is about the File Manager
and the map rather than about how the volume got there.

**The panel.** `CLAUDE.md` has asked since before there was a cdev
whether a period-style one behaves under 9.2.2's Appearance Manager. It
does, and it now does something as well as drawing: the window comes up
titled `MacMount` in Platinum chrome at the size the System 6 `DITL`
gives it, Load Image opens Standard File, the image is chosen, Mount
mounts it, `Test Volume` appears on the desktop and the panel says
**"Mounted read-only on drive 5."** **One rectangle serves System 6, 7,
7.5, 8.1 and 9.2.2** — four measured origins.

**MMProbe** comes up under Mac OS 9's own 68K emulator: the only evidence
for `CLAUDE.md`'s "a 68K DRVR runs everywhere, including under emulation
on PPC" that is not reasoning.

**And the panel rows above this one are older than they look.**
`tools/qemu/panel.py` kept its own copy of the panel's `DITL`
rectangles, M52 moved every one of them, and the copy was not updated —
so from M52 until now this tier clicked 30 pixels above Load Image, onto
the explanatory text, which is disabled and reports nothing. The
sequence carried on and photographed a panel nobody had pressed, and
exited 0 each time. The same defect, in the same shape, as the Quadra
one M54 found; `tools/ditl.py` now reads the rectangles out of
`mac/mm_cdev.r` for all three harnesses so that a fourth occurrence is
not possible.

**What runs now**, end to end, and every frame of it is the M52 list on a
tier that had never photographed it:

| step | what the screen showed |
|---|---|
| the panel opens | Platinum, one `DITL` at a fourth origin: Load Image and Install across the top, an empty list with its scroll bar, Unload, Mount and Locked disabled |
| Load Image… | Standard File, in the Startup Items folder the cdev was launched from — **the first click to land on this tier since M52**, and exactly what the stale coordinate broke |
| Desktop, then the volume | `MacOS9Lives`, listing `Test.img` |
| the image chosen | the box: "The image is loaded, but the file could not be locked: error -44. Lock it yourself in the Finder's Get Info." — decision 35 meeting a write-protected CD, which is the recorded result for this tier |
| the box dismissed | the row: `Test.img`, `Raw image, HFS, 800K`, selected, Unload and Mount enabled, Locked unticked and disabled |
| Mount | `Test Volume` on the desktop, and the button retitled **Unmount** with Unload greyed — the list acting on the selected row |
| the volume opened | `1 item, 785 K available`, `Read Me`, the padlock in the header |

**Two things had to be brought up to M52, not one.** The rectangles were
the first — the click landed 30 pixels high, on disabled text. The box
was the second: since M52 the panel says everything in a modal box, and
this harness never dismissed one, so the load step's box was still on the
screen when the next step clicked Mount. `alert_ok()` reads that box's
rectangle and its OK button out of `mac/mm_cdev.r`, so it cannot go stale
either.

**And both teardown callers run here too**, which is decision 33's pair on
the tier that could not press a button until now:

- `--unmount`, the panel's own button: the volume leaves the desktop and
  the row comes back to `Test.img` / `Raw image, HFS, 800K` with **Mount**
  and Unload live again. Same end state as Mac OS 8.1's.
- `--put-away`, the Finder asked with Command-Y: Mac OS 9 asks first, in
  the wording it uses for a disk that is not ejectable — decision 27's
  `diskInPlace = 8` read back to us — the volume goes, and **the row
  stays**, loaded, with Unload live and the button back to Mount. Same
  end state as the button's, and as Mac OS 8.1's after the Trash.

**That last line was recorded the other way round once**, and what
settled it is three runs and one photograph nobody had taken. The M55
run reported the panel coming back **empty** after the Put Away — no row
at all — which is not what `reconcile` in `mac/mm_cdev.c` says happens,
and it was written down as a disagreement rather than smoothed over.
Repeating it three times on an idle host, on the same build and the same
command, gives the row kept every time:

| shot | what it shows |
|---|---|
| before the Command-Y | the row **loaded** — `Test.img` / `Raw image, HFS, 800K` — so it was never an adopted row, which was the first thing §2.11 asked |
| between the Finder's confirmation and the reactivation | the volume off the desktop and the panel, **still in the background**, already reconciled: row kept, Unload live, button back to `Mount` |
| after the click on the title bar | the same row, selected, `Mount` |

The middle frame is the one that was missing, and it answers more than
the question it was taken for: **the panel reconciles while it is not the
front process**, so what the reactivation does here is bring forward a
panel that is already right rather than make it look. On this tier the
cdev is its own application — `MacMount` in the application menu — and it
keeps getting null events behind the Finder. `MACOS-NOTES.md` has that as
an entry, because it is what makes the reactivation not the interesting
moment.

**What the M55 run actually saw is not recoverable**: its photographs
were in `build/`, which is not kept, so there is nothing left to
re-read. Three runs agreeing with the code is what stands, and the
single earlier reading is recorded here as having been wrong rather than
explained.

*The boot is a coin toss on a loaded host and that is worth writing
down*, because it decides how long this tier takes to answer anything:
OpenBIOS stopped after `Trying cd:,\:tbxi...` on five of the seven runs
attempted while a sibling project had the other core, each after the
harness's own reset-and-retry. With the host idle it booted in about a
minute and the whole sequence took two.

**Mac OS Extended host volumes are read rather than refused**, since
decision 38, and the two halves of that have very different standing.

*The parsers are checked against Apple's own bytes.* `make test` runs
`tests/unit_hfsplus_real.c` over a 64 MB disk **Drive Setup 1.9.2
initialised on Mac OS 9.2.2** — Apple's partition map, Apple's drivers,
the volume left Extended the way Drive Setup leaves it — with `Test.img`
copied onto it **by the Finder**. The whole chain runs on the host:
partition map, HFS wrapper, embedded-volume offset, HFS+ volume header,
a catalog with 4096-byte nodes and two-byte keys, a file record, its
extents — and then all 800K at those extents is compared against the
fixture, not a sample of it. Two mutations of the record offsets were
confirmed to turn it red. The disk is in `qemu/`, uncommitted; the test
skips without it.

*And the Mac-side half has now run.* `tools/qemu/panel.py --host-disk`,
on a disk `mkdisk.py --extended` had Drive Setup initialise: the Finder
copies `Test.img` onto the Extended volume, Load Image picks it off
**that** volume, and Mount gives

    Test.img
    Raw image, HFS, 800K
    Read-only  ☑  Locked. Change it in the Finder's Get Info.
    Volume: Test Volume
    Mounted read-only on drive 9.

So the wrapper arithmetic, the HFS+ volume header, the 4096-byte catalog
walk and the panel's lazy four-kilobyte buffer all ran on a Macintosh,
and decision 35's lock bit was set on an HFS+ volume too. "Volume: Test
Volume" is the name the File Manager read out of the image **through the
composed map**, so the map is right at least as far as the volume it
presents.

*And the probe has now seen one, which is the half that was missing.*
Every HFS+ result above came either from the panel — a mount that
succeeded, which says the map is right as far as the volume it presents —
or from a host-side test. The two-way check had never run against one:
`tools/qemu/disk.py` fills its test volume with `hformat`, and `hformat`
writes HFS. `probe.py --host-extended` attaches the disk the Finder
filled instead, and MMProbe reads every sampled block twice — once
through the File Manager and once through the disk driver at the offset
the composed map gives — and compares them:

    image volume    untitled
    file bytes      819200
    host runs       1
    extents from    1
    host is HFS+    1
    catalog is the source
    composed extents1
    blocks compared 62
    map agrees with the disk
    volume name     Test Volume
    RESULT: mounted and read

`paths deferred 4` in the same photograph, so Apple's `.ATADisk` answered
four of the driver's reads later rather than inline, and the fLock
sequence decision 35 needs ran on an HFS+ volume too: 0 before, `SetFLock`
0, 1 after.

*And once more with the host volume torn up*, which is the run that could
have gone red: `probe.py --host-extended qemu/host-extended-frag.dsk`, the
33 MB Mac OS Extended disk M45 had the Finder fill and punch holes in.

    image volume    untitled
    file bytes      6291456
    host runs       11
    overflow runs   8
    xt tree depth   1
    host is HFS+    1
    catalog is the source
    composed extents11
    blocks compared 64
    map agrees with the disk
    volume name     Frag Volume
    RESULT: mounted and read

**Eight of the eleven runs came out of the HFS+ extents overflow tree**,
which a catalog record's eight descriptors could not hold — and that walk
had run on Linux (`tests/unit_hfsplus_real.c`) and never on a Macintosh.
Here the Macintosh does it: descends the tree, composes an eleven-extent
map out of what it finds, mounts on it, and the two-way check agrees on
all 64 sampled blocks. `paths deferred 2` in the same photograph.

**The volume is called `untitled`, and that is why MMProbe can now find
its volume by the FILE.** Every other tier hands the machine a volume this
repository wrote and named `MMTest`; nothing on Linux writes HFS+, so this
disk is one Drive Setup initialised and Drive Setup names its volumes
`untitled`. So the named volume is looked for first and, failing that, any
volume other than the shell's own whose root holds `Test.img` — found by
looking, then checked by holding the very file the capture is about to
open, which is decision 30a's shape. The report prints which volume
answered when it is not `MMTest`.

**And it unmounts.** `tools/qemu/panel.py --unmount` mounts, opens the
volume in the Finder, closes that window, and clicks Unmount: the volume
leaves the desktop and the panel comes back to "No image loaded", Volume:
(none), with Mount and Unmount both disabled. That is the whole round
trip on this tier, and it is decision 33 — the caller unmounts in
application context and the driver's eject then finds no volume.

Mac OS 9 behaves as System 7 does here, not as System 6 does: the Finder
holds a mounted volume's desktop file open on 6.0.8, so the button is
refused with `fBsyErr` there and the Trash is the gesture that works.
`MACOS-NOTES.md` has that, and this tier now extends it upward.

**And the other caller.** `--put-away` has the FINDER do it — decision
16's other gesture, Command-Y on the selected volume. Mac OS 9 asks
first, in the wording it uses for a disk that is not ejectable:

    Do you really want to remove the disk "Test Volume" from the
    desktop?  It will reappear on the desktop when the computer is
    restarted.

That is decision 27's `diskInPlace = 8` being read back to us. OK, and
the volume goes. *(The quotation was "It will **not** appear" here until
M56 photographed the alert again — the same sentence with the opposite
sense. Nothing rests on which, since what makes it decision 27's is the
Finder treating the volume as a disk it cannot eject either way, but a
misquoted alert is exactly the kind of thing the next reader would
believe.)*

The panel of that era then reported **"No image loaded"** — not merely
"no volume". It was not asked to unmount anything and had no way of
knowing; what it found when it looked was the volume gone (decision 28).
That is the case `mac/mm_cdev.c` describes as "the user drags the volume
to the Trash and the Finder unmounts it without telling anybody", reached
on this tier for the first time. *M56 found that the looking does not
wait for the front: the cdev is its own process here and reconciles
behind the Finder.*

*What is NOT run here is the drag itself.* Two attempts put the drop
about twenty-five pixels wide of the Trash, which the Finder reads as
"leave the icon here" — so the volume was merely moved and the panel went
on reporting it mounted. The mid-drag photograph is what said so, and it
is why this tier uses Put Away: the same request to the Finder, made by a
gesture that cannot miss. The drag is exercised on the Plus and on the
Quadra.

*And the mounted volume opens in the Finder*, which is what every tier
below shows and what says the File Manager walked the image's own catalog
through the composed map rather than merely reading its name:

    Test Volume — 1 item, 785 K available
    Read Me

**And the same with the image on the Mac OS Extended disk**, which is the
whole chain in one photograph: `untitled` holding `Test.img`, `Test
Volume` open beside it listing `Read Me`, and the panel reporting
"Mounted read-only on drive 9". So on Mac OS 9.2.2 an image on an HFS+
volume is found through that volume's catalog, mounted, and then read by
the File Manager through the composed map.

*Incidentally measured off that disk:* its catalog uses 4096-byte nodes
and its extents overflow tree uses 1024 — which is how the first mutation
announced itself.

**And a second disk, deliberately fragmented, exercises the HFS+ extents
overflow tree.** A catalog record holds eight descriptors and most files
never need more, so one had to be made: `tools/qemu/panel.py
--fragment-host` fills a 33 MB Mac OS Extended volume with 48 files of
600K, has the Finder throw away every second one, empties the Trash, and
copies a 6 MB image into what is left. It lands in ten holes, so two of
its extents are in the overflow tree — the first thing this project has
put there on HFS+. `unit_hfsplus_real.c` walks it, refuses to pass if the
file turns out to be in eight extents or fewer, and compares all 6 MB.
Mutating the key's start-block offset makes it fail at the overflow walk,
which is what says the walk is what ran.

**What the refusal was, before that, and the run that produced it.** Drive Setup
defaults to **Mac OS Extended**, so a real Mac OS 9 disk is HFS+ and
MacMount will not read an image off one. That is now measured rather than
asserted: `tools/qemu/mkdisk.py --extended` has Drive Setup initialise a
disk the way it does when nobody stops it, `tools/qemu/panel.py
--host-disk` has the **Finder** copy `Test.img` onto it — nothing on
Linux writes HFS+, so the Macintosh has to put it there — and the panel
says

    That disk is Mac OS Extended.

with Mount disabled and no volume. `make macos9`.

**What Drive Setup actually writes is an HFS WRAPPER**, which is why the
refusal comes from `embeddedHFSPlus` and not from the bare `H+`
signature: block 2 of that partition is a real HFS master directory
block, named `untitled`, with `drEmbedSigWord` = `'H+'` at offset 124.
Read off the disk image on Linux, so it is the bytes and not an
inference. The bare-signature branch is covered on the host (`make
test`) and no disk here produces it.

The refusal is required rather than polite: the VCB the HFS+ File Manager
keeps has HFS-shaped fields whose values are not the volume's, so without
it the capture would compose a map naming somebody else's blocks. Both
guards would catch this one — the wrapper check first, the VCB
cross-check behind it — and the first is checked first because it is the
one that can say *which* format it is.

**What has actually been through it here**: a raw HFS floppy image, from
a hard disk and from a CD; and an ISO 9660 image, through Apple's Foreign
File Access, which Mac OS 9 ships in its own Extensions folder. The other
containers are the same code and have not been run on this tier.

**And one thing only this tier has produced.** Apple's host drivers
return a read **asynchronously**, where every host driver below completes
inline — which is why the deferred branch has needed a test shim
everywhere else. The volume mounts and reads back through it.

**A completion arriving from outside the call, with the application doing
nothing but spin — run, and on Apple's own driver.** `probe.py --on-cd
--cold`, Mac OS 9.2.2, `.AppleCD`, `testdrvr/mm_defer.c` nowhere near the
machine:

    async block        0      ioResult at once  1
    async tries        1      waited ticks      2
    spins waiting  11093      ioResult after    0
    ioActCount       512      async mismatches  0
    paths sync         0      paths inline      1
    paths deferred    11      paths steps      12

`PBReadAsync` came back with the request outstanding, MMProbe then turned
an empty loop 11,093 times over two ticks with no event loop and no
Toolbox call in it, and the answer landed anyway — and the 512 bytes it
landed are the same 512 the plain path reads. Nothing in the program
delivered it, so what did is the interrupt. `paths deferred 11` of 12
says the branch was the ordinary path on that run rather than the lucky
one.

**What makes it repeatable is the LINUX host's page cache, not the
Macintosh's.** Warm, the same command deferred 1, 2 or 3 steps of about
fifteen, and the hunt caught an outstanding read on two of the four
CD-ROM runs and on neither hard-disk one. `--cold` is `cache=none`
(O_DIRECT) on the drive the image is on, and the emulated drive then
takes a real disk's time to answer. Nothing in the guest changes.
`MACOS-NOTES.md` has it, and `make macos9` runs it.

**Cold and on the hard disk it is not caught, and that is the same
finding.** `.ATADisk` deferred 13 of 17 steps and all six attempts still
read `ioResult` 0: that drive answers before the instruction that looks.
Deferring and being caught deferring are two different things and the
second needs the slower device.

The wait behind those numbers used to be a spin COUNT of 400000, which is
a real duration on a Macintosh Plus and microseconds on a G4, so it
expired before the read landed and the run compared a buffer that had not
arrived — `ioResult after 1` with `async mismatches 0` beside it, a green
result that could not have gone red. It waits on `TickCount` now. On
System 6.0.8 at the 1 MB floor it reports `waited ticks 0` — the right
answer where the host completes inside the call — and `waited ticks 0`
again through the deferring shim, where the request really is outstanding
and the probe delivers the answer itself before the wait.

**Two harness facts were wrong before this tier was driven properly**,
and both are in `MACOS-NOTES.md`. Mac OS 9.2.2 was recorded as impossible
to click; it is not — `via=pmu`, which every guide recommends, has no
pointer this harness can aim, and `via=cuda` boots 9.2.2 just as well and
has ADB. And a hand-built Apple Partition Map was recorded as enough for
a hard disk; it is not — Mac OS 9 wants Apple's driver partitions, which
Drive Setup writes and `tools/qemu/mkdisk.py` now has it write.

**And two more, from driving it to a mount.** Standard File is navigated
from the keyboard here, because a mouse that misses inside a modal dialog
still produces a photograph — one run aimed with a calibration that had
measured a redrawing window instead of the pointer, and photographed a
panel that had been handed the cdev's own empty data fork. The
calibration now rejects its own implausible answers, and the boot is
waited for rather than counted out.


### The two routes to a file's extents, on every tier

`FSFCBLen` decides which route the capture takes and nothing else does:
the File Manager's file control block array where it is 94 bytes, the
host volume's catalog where it is not. Only Mac OS 9 takes the second
one — so left alone it would be a route proved on the one tier that
cannot speak for the others.

So MMProbe asks for the catalog's answer **on every tier**, whichever
route the capture used, and compares the three descriptors. It reads the
control blocks itself to do it, rather than calling the capture's reader,
because an answer compared with itself is decision 24's green result that
could not have gone red.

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

The host volume's master directory block is read on every one of those
too, and required to agree with the VCB about allocation block size,
start and count — which is what turned `volStartBlock = 0` from an
assumption into a check. `MACOS-NOTES.md` has why a partitioned disk
does not break it.

**And the route is now TAKEN on a 68000, not only compared on one.**
Everything above compares three descriptors; what it could not say is
that a map *composed* from them reads correctly anywhere but Mac OS 9,
because Mac OS 9 was the only machine with no choice. `probe.py
--catalog` leaves a marker file that asks for the catalog walk on a
Macintosh Plus whose file control blocks are perfectly readable
(`kMMRouteCatalog`, decision 14 — keep the other path live and
selectable). The capture is the ordinary one in every other respect, so
the two-way read that follows is the same question asked of a map the
catalog built, and the FCB array is still there to be compared with.

All three on a **Macintosh Plus under System 6.0.8 at the 1 MB floor**:

| `probe.py --catalog …` | runs | tree | seams | composed | catalog agrees | blocks | map agrees | mounted |
|---|---|---|---|---|---|---|---|---|
| `hfs_800k.img`, contiguous | 1 | — | 0 | 1 | ✓ | 62 | ✓ | ✓, read back |
| the same, `--fragment` | 7 | 1 deep, 2 records | 0 | 7 | ✓ | 62 | ✓ | ✓, read back |
| `dc42_800k.image`, `--deep-tree` | 26 | 2 deep, 33 records | 25 | 26 | ✓ | 62 + every seam | ✓ | ✓, read back |

The third is the one the suite keeps, because it is the hardest map to
compose rather than the easiest: 26 runs, found by descending an index
node, with every seam falling inside a 512-byte volume block. `Test
Volume` mounted on drive queue entry -3, `Read Me` listed and read
through the File Manager, and `MacMount 800K HFS fixture.` read back out
of it.

What is still true is that the *capture* chooses this route on Mac OS 9
and nowhere else. The marker is MMProbe's and the panel has no such
switch: `kMMRouteAsk` is what `mac/mm_cdev.c` passes, at all four of its
call sites.

### On a Macintosh, fragmented

| image | runs | tree depth | blocks agree | seam blocks | deepest skew | mounts | file read back |
|---|---|---|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 7 | 1 | 62/62, 4M and 1M | 0 | 0 | ✓ 4M, 1M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2 | 7 | 1 | 62/62, 1M | 6/6 | 0 | ✓ 1M | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 5 | 1 | 46/46, 1M | 2/2 | 1568 | `-57` | — |
| `dc42_800k.image`, **deep tree** | 26, 23 from the tree | **2** | 62/62, 1M | 25/25 | 0 | ✓ 1M | ✓ |

Three shapes of seam, and they fail in three different places.

**Raw HFS** has none. Its runs begin on 512-byte boundaries because
allocation blocks are multiples of 512, so both zeroes there are facts
about the format rather than gaps in the testing. What it does exercise is
the extents overflow B-tree: three descriptors out of the FCB, four more
out of the tree, seven runs after merging.

**Disk Copy 4.2** puts its payload 84 bytes into the file, so every one of
its six run boundaries falls *inside* a 512-byte volume block — the first
428 bytes of that block in one place on the disk and the last 84 somewhere
else entirely. Impossible to describe until the volume was addressed in
bytes.

**The 2352-byte track** splits inside a sector's *payload*, which needs
`sectorSkew` on top of that: a run boundary aligns with a 2352-byte sector
only once in 147 allocation blocks, so this is the normal case for a
fragmented track and not the exotic one. "deepest skew 1568" is the proof
the run reached it — a seam in the ECC field would have needed no skew and
reported zero, which is what the first attempt did.

**The deep-tree row is the same Disk Copy image and a different question**
— not about seams, about how its runs were *found*. The other three rows
have `depth 1`: the extents overflow tree is a single leaf, which is what
a volume with one fragmented image on it always gives, so the descent
through index nodes in `mm_btree.c` had never run anywhere but the host.
`--deep-tree` puts five more fragmented files on the volume purely to
fill that leaf, and the tree grows a root index node above it. `depth 2`
on the screen is what says the descent happened; 23 runs out of the tree
and 25 agreeing seam blocks are what say it descended to the right leaf.

Its `-57` is `noMacDskErr` and says nothing about the map: the 46-block
comparison is what verifies the map. **Every `-57` and `-58` in the three
tables above is a machine with nothing that would claim an ISO 9660
volume at that moment** — which on 6.0.8 and 7.0.1 is a System that does
not ship the modules, and on 7.5.3 is MMProbe's own stub sitting in
`ToExtFS` in front of a System that does (see the 7.5.3 section). Give
the machine Apple's translators, or on 7.5.3 merely keep the stub out,
and the same images mount.

**"seam blocks 6/6" means all six were read and compared, not sampled.**
The probe finds them from the composed map and checks each one explicitly,
because sixty-two samples across sixteen hundred blocks would miss every
one of them and report success.

Three of the contiguous results are worth reading carefully.

**Disk Copy 4.2 is the hardest read case.** Its payload starts 84 bytes
into the file, so no block of that volume is device-aligned and every one
goes through the bounce buffer. It mounts.

**The 2352-byte CD track agrees byte for byte.** Every one of those 42
blocks needed the sync pattern and header stripped and the ECC skipped, on
a Macintosh Plus, against what the File Manager reads out of the same file.
The sector unwrapping is verified; only the file system on top is not.

**`-57` is `noMacDskErr`, not `extFSErr`** — those are −57 and −58, they
say opposite things, and this document had them the wrong way round for
four milestones. It means the File Manager did not recognise what was in
block 2, which for an ISO 9660 volume is correct and expected. It does
*not* mean the File Manager asked for an external file system.

It did ask, though, and that is now measured rather than inferred: with a
stub in `ToExtFS`, mounting the ISO calls the hook once, with `_MountVol`
and our own drive number, while mounting an HFS image never calls it at
all. So the drive queue entry we invent is offered to an external file
system exactly like a real one.

What is **not** in this configuration is an ISO 9660 volume actually
mounting: the test volume here carries none of Apple's modules, which is
what the `-57` rows above are. When these runs were made, that it should
mount with them was Apple's documentation composed with the measurement
above — a sound argument and not a result. It is a result now, at the
1 MB floor: **With Apple's external file system installed**, below.

**The image file the driver carries comes back exactly once.** Measured
on System 6.0.8 at 1 MB and on System 7.0.1, on a fragmented Disk Copy
image: the driver carried refNum 566 through the mount, the unmount
returned 0, the first ask gave back 566 and the second gave 0. The second
number is the one worth having — a reference number handed out twice is a
file closed twice, and by then it names whatever opened in between.

What that does **not** show is the file being closed — a reference number
is a number. Observing it from outside means deleting the image in the
Finder and watching it go, which is `panel.py --delete-image` and is run
on both systems: **The control panel**, below.

**A host read still outstanding when Prime returns — run, and it
works.** The `.MMDefer` test driver holds the answer to a read and
returns in progress; the probe delivers the completion afterwards by
calling IODone itself. On System 6.0.8 at 1 MB the request sits at
`ioResult` 1, one finish completes it with 512 correct bytes,
`.MacMount` reads back `deferred 1, busy 0`, the bytes match the
plain-path read, and a volume mounted through the deferring shim reads
back through the File Manager. Reaching it found one real bug —
`PBReadAsync` returns 1, not `noErr`, when the host will finish later —
and one correction on documented grounds, `DrvrIOComplete` calling
IODone rather than jumping to it. What this run does *not* prove is
interrupt level on a 68000 — the probe delivers the answer itself, from
application context. A host driver doing it unasked is Mac OS 9 and
Apple's own, above.

**And it reported one number wrongly until this was re-run.** The
asynchronous hunt treated `PBReadAsync`'s positive return as an error,
broke out of the loop before recording anything, and printed `ioResult at
once 0` for the request it had just found outstanding — the one tier
where the Device Manager answers 1 rather than `noErr` for "in progress"
being the one tier the defect could show on. It reads `1` now, beside the
`finishes 1` that completes it.

That run is now part of `make macprobe` — `probe.py --defer` — rather
than something to remember, because no disk on *these* two emulators
defers on its own and the branch is otherwise never entered on them.
Mac OS 9.2.2's does; see "Never run anywhere". It also reports which driver
serves the host volume **by name** and not only by reference number:
`host disk drvr  -2 .Sony`. The number moves between runs (-2 and -5) and
the name is what says the two are one driver, Mini vMac having made unit
1 an alias of unit 4.

**MFS mounts, and what changed was the fixture.** `mfs_400k.img` used to
report `-60`, `badMDBErr`, and this document used to explain that the
number said nothing about MFS: the fixture was a master directory block
with no directory and no allocation map behind it, and the File Manager
was right to refuse it. It is a whole volume now — MDB, volume allocation
block map, twelve directory blocks and a file — and it mounts on a
Macintosh Plus under System 6.0.8 at the 1 MB floor and under System
7.0.1, with `Read Me` listed and its 27 bytes read back through the File
Manager.

Nothing in MacMount changed. MFS is in ROM beside HFS, so this needed no
translator and no code: the same driver, the same map, the same 512-byte
blocks.

**The blocks the file system asked for are what say it is really MFS**,
and not something else that mounted: `2 3 4 5 6 7 8 9 10 11 12 13 14 15
16` — block 2 for the master directory block, 3 for the rest of the
allocation block map, 4 to 15 for the flat file directory, and 16 for the
file's first allocation block. That is the MFS layout and nothing else
has it; an HFS volume asks for a B-tree.

**The fixture was checked before MacMount ever saw it.** It is handed to
the same emulated Macintosh Plus as an ordinary floppy first, and the
ROM's own File Manager mounts it: `MFS Disk`, one item, `Read Me`, 386K
available. That step is the whole reason to believe the result — nothing
on Linux writes MFS, `tools/make_fixtures.py` builds it from the format
as Inside Macintosh gives it, and a fixture checked only by the reader
that wrote it proves that two pieces of our code agree. The path table
that `iso_basic.iso` did not have is what this precaution is for.
`make macmfs` runs it, and then both probes; `panel.py --as-floppy` is
the step itself, and it is not about MFS — any fixture can be held up to
the ROM this way.

### Writing, into a shadow — **parked; a record, not a claim**

The shadow machinery is out of the driver, the mac layer, the panel and
MMProbe (`CLAUDE.md` decision 36). `probe.py --write` refuses rather than
running, so nothing below is re-run by `make macprobe`. It ran, on the
build of 2026-08-28, and is kept because it is what a build that offers
writing again has to reproduce.

The core logic it was built on is NOT parked and is still checked every
`make check`: `shadow`, `shadowvol`, `merge` and `write` in the table
above.

#### What it produced when it ran

`tools/vmac/probe.py --write` mounts the image for writing and asks four
questions with four different failure modes. The counters come out of the
driver's own Status call, because correct bytes do not say which path
produced them: a driver that quietly wrote through to the image would pass
the read-back and fail the base check, and one that kept the write in a
buffer would pass both and report no shadow writes at all.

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

**The checksum is the row that matters** and it is taken over every one of
the first 96 volume blocks, not a sample: that range holds the master
directory block, the allocation bitmap and the start of the catalog, which
are exactly what HFS rewrites when a file is created. It is read through
the *image's* map at device offsets, so it is the bytes on the user's
disk and not a cached idea of them. `PBFlushVol` runs before the second
reading, because without it the comparison would be against writes that
had not happened yet — a green result that could not have gone red.

The fragmented column is the whole machinery at once: the image's payload
starts 84 bytes into a file in seven pieces, so every volume block is
device-unaligned and six of them are assembled from two places on the
disk; the shadow it writes into is itself in seven pieces, four of them
found by walking the extents overflow B-tree. Both maps are read and
written through the same bounce buffer, and the base image still checksums
identically.

What has **not** run: a merge, on any tier above `link`. There is nothing
to drive one — `OPEN_ITEMS.md` §2.4.

### And by clicking — **no longer offered, and kept as a record**

This build does not mount anything for writing: `MM_WRITE_IMPLEMENTED` in
`mac/mm_cdev.c` is 0 and the checkbox these runs ticked now shows the
image file's own locked bit and is permanently inactive (decision 35).
`tools/vmac/panel.py --write` refuses rather than clicking a dead control,
and `make maccdev` no longer invokes it.

Everything below **did run**, on the build of 2026-08-28, and is left here
rather than deleted: it is what the write path is known to do, and what a
build that offers it again has to reproduce. It is not a claim about what
`make maccdev` checks today.

`tools/vmac/panel.py --write`, on the panel tier, which is the only one
with a Finder on the machine.

The two systems take the volume away differently and both halves run,
which is the same split the read-only sequence has: System 6's Finder
holds the volume, so the Trash is the way and no panel is running when it
happens; System 7's does not, so the panel's own Unmount succeeds — and
that is the path that deletes the shadow file.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the checkbox ticks, and says what writing costs | ✓ | ✓ |
| mounts, and the status line says "changes are discarded" | ✓ | ✓ |
| the volume opens in the Finder | ✓ | ✓ |
| **File > New Folder makes a folder on it** | ✓ | ✓ |
| dragging to the Trash takes the volume away | ✓ | — |
| the panel, opened afterwards from nothing, reports the state | ✓ | ✓ |
| the panel's own Unmount, which is what deletes the shadow | — | ✓ |
| the driver's log, read back by MMLog | ✓ | ✓ |

The log is the row that says what the folder cost, and it is saved off
the machine as text rather than photographed:

    open -32 0
    shadow 512 1600
    mount 7 1600
    shread 2 1 ... shwrite 2 1 ... shwrite 16 1 ... shwrite 19 1

Block 2 is the master directory block and 16 to 19 are the catalog: the
Finder rewriting the volume, every block of it going into the shadow.

**On System 7 the writable run is `--no-prime`, and that is a failure
being recorded rather than a detail.** A writable image that already
carries an old-style `Desktop` file makes that Finder convert it to a
desktop database when the volume appears, and the conversion stops the
machine — "Finder: illegal instruction", before anything has been
clicked. Three runs bound it and none of them is the driver:

| | result |
|---|---|
| the same image, read-only, System 7 | mounts, opens, reads — ✓ |
| the same image, writable, System 6 | mounts, folder created — ✓ |
| the same image, writable, System 7, **primed** | Finder bombs at the mount |
| the same image, writable, System 7, no Desktop file | mounts, folder created, unmounts — ✓ |
| `MMProbe --write` on System 7 (no Finder) | every check green |

So writing works on System 7 and the desktop-file conversion does not,
and nothing narrower than that has been established. It is not diagnosed
further and it is not worked around in the code — `OPEN_ITEMS.md` §2.4.

**On System 6 the drive queue entry is left behind** after the Trash, and
the panel says so. That Finder ejects before it unmounts, so the eject
arrives while the volume is still live — the one case `drvr_eject` has to
refuse rather than deadlock in. `MACOS-NOTES.md` has it; it is the
System 7 behaviour arriving on System 6, and the panel's Unmount clears
it.

## With Apple's external file system installed

Every `-57` and `-58` above is a machine with nothing on it that could
claim an ISO 9660 volume. `probe.py --extfs` and `panel.py --extfs` put
Apple's Foreign File Access and its two File Access modules in the System
Folder — version 5.0.1, out of the CD-ROM software distribution
`tools/vmac/setup.sh` fetches and unpacks — and the same images become
volumes. `make macextfs`.

| image | system | runs | seams | deepest skew | blocks agree | mounts | root listed | file read back |
|---|---|---|---|---|---|---|---|---|
| `iso_basic.iso` | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | `README.TXT`, `DATA.BIN` | ✓ |
| `iso_basic.iso` | 7.0.1, 4M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode1_2352.bin` | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_mode1_2352.bin`, fragmented | 6.0.8, 1M | 5 | 2/2 | 1568 | 46/46 | ✓ | the same | ✓ |
| `cd_mode1_2448.bin` — 2352 + subchannel | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_audiofirst_2352.cue` → the `.bin` it names | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `hs_basic.iso` — High Sierra | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |
| `cd_manytracks.cue` → the `.bin` it names, 40 tracks | 6.0.8, 1M | 1 | 0 | 0 | 46/46 | ✓ | the same | ✓ |

"file read back" is `README.TXT` opened on the mounted volume and its 27
bytes compared: `MacMount ISO 9660 fixture.` — File Manager → ISO 9660
File Access → `.MacMount` → the host disk's driver, and back.

**The last row is the one worth having.** A 2352-byte Mode 1 CD track in
five runs, two of which come out of the extents overflow B-tree, with a
run boundary 1568 bytes into a sector's payload, sync pattern and header
stripped and ECC skipped per sector, every block assembled through the
bounce buffer — and an ISO 9660 file system mounted on top of all of it,
at the 1 MB floor. Every piece of machinery this project has built, in
one run.

**Nothing in MacMount changed to make any of it happen.** The driver
presents 512-byte blocks exactly as it does for HFS, the map is the same
map, and no code anywhere is selected by file system. That was the bet the
file-system layer was designed on, and it is the result.

**`root listed` is a measurement and not decoration.** The first run
mounted the volume, reported `MACMOUNT TEST` and 23 blocks — and had an
empty root, because `tools/make_fixtures.py` wrote `path table size 0`
and Apple's translator finds directories through the path table. Volume
name and size right, contents absent: a volume that mounts and looks like
a working volume, which is the failure `CLAUDE.md` decision 19 is about.
Had the probe only tried to open a file by name, the run would have shown
one error on a screen full of correct numbers. The fixtures now carry both
path tables; our own parser still does not read them.

**Two probe calls had to change, and they are about the File Manager
rather than about us.** `PBGetCatInfo` and `PBHOpen` with `ioDirID = 2`
answer `-120` on a volume Foreign File Access has just mounted — an
external file system serves the calls it chooses to, and a directory ID
is an HFS idea. The flat `PBGetFInfo` and `PBOpen` work on both kinds of
volume, and are what the probe uses now.

**High Sierra reads, and how it got there is the part worth keeping.**
`hs_basic.iso` is a hand-written High Sierra volume — the format ISO 9660
was standardised from — and Apple's third translator, installed beside
the other two in every run above and never before given anything to do,
mounts it: `MACMOUNT TEST`, 23 blocks, `README.TXT` and `DATA.BIN` listed
by the Finder, and 27 bytes read back through the File Manager.

It did not, for a day. The volume mounted, named itself correctly,
reported the right size — and had an empty root, with `PBOpen` answering
`-120` and a Finder in memory calling the disk damaged. That is a volume
that mounts and looks like a working volume, which is the failure
`CLAUDE.md` decision 19 is about, and the same shape `iso_basic.iso` had
before it grew path tables.

**What found it was an instrument, not another guess.** Two fixture
variants had already been tried on the machine and neither moved it.
`say_asked_blocks` in `mac/mm_probe.c` reads the driver's own log after a
mount and prints the volume blocks the file system asked for, in order —
the mount seen from the other side:

    ISO 9660      blocks asked for 10   2 0 64 0 64 68 64 76 80 84
    High Sierra   blocks asked for  6   2 0 64   68 64 76
    High Sierra, once fixed          9  2 0 64 68 64 76 80 84 84

Sector 16 is blocks 64-67, the volume descriptor; 17 is 68, the
terminator; 19 is 76, the big-endian path table; 20 is 80, the root
directory; 21 is 84, the file. Both volumes read the path table and only
one went on to the root, which turned "something is wrong somewhere" into
one structure.

**And the structure was settled against a real disc rather than reasoned
about again.** The PC-SIG Library on CD ROM, Ninth Edition (1990) is a
genuine High Sierra disc on the Internet Archive; three HTTP range
requests — 2 KB at sector 16, then the path tables its own pointers name
— gave the record layout directly. It puts the **extent first**, where
ISO 9660 puts the two length bytes, and swaps those two bytes as well.
Both readings tried before were wrong the same way, and Apple's module
was taking the extent's leading bytes as a name length. `MACOS-NOTES.md`
has the layout and the offsets.

**What has not run:** writing to any of this, which does not exist
anywhere (§2.4).

## The control panel

`make maccdev`, on a Macintosh Plus booted with the Finder and driven by
the mouse — **System 6.0.8 at 1 MB**, the floor target, with the Finder and
the Control Panel desk accessory in memory beside the panel; System 7.0.1
at 4 MB, which is the least it boots in. Every row is a photograph in
`build/vmac/panel-*.png`.

The two systems take the volume away differently and both halves run,
which is the same split the read-only sequence has: System 6's Finder
holds the volume, so the Trash is the way and no panel is running when it
happens; System 7's does not, so the panel's own Unmount succeeds — and
that is the path that deletes the shadow file.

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

### The list, and more than one image at once

`panel.py --both`, which exists for one click: the second image's Mount,
pressed in **row 1** while row 0 still holds a mounted volume. A run that
pressed row 0's would have mounted nothing and looked identical from
outside, which is why the sequence names the row rather than the button
(decision 24).

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| a row per loaded image, with its own Unload and Mount | ✓ | ✓ |
| a second image is loaded while the first stays mounted | ✓ | ✓ |
| Unload is grey while that row's volume is up | ✓ | ✓ |
| the row's one button says Mount, then Unmount | ✓ | ✓ |
| **both volumes mounted at the same time** | refused, by name | **✓** |
| both volumes on the desktop together | — | ✓ |
| mount slots `.MacMount` took at Open | **1** | 4 asked, ≥2 used |
| system heap after one mount, free / largest block | 5980 / 3170 | not measured |
| the machine is still running afterwards | ✓ | ✓ |

The refused cell is the measurement, not a gap: the System 6 system heap
is fixed at boot and has room for one mounted volume, so `.MacMount` took
**one mount slot** at Open and the panel says **"This machine has room
for one volume at a time. Unmount the other one first."** and stays up.
Before that gate existed, the same click filled the screen with stripes —
at 1 MB and, identically, at 4 MB. `MACOS-NOTES.md`, "The System 6 system
heap has room for one mounted volume, not two".

### An image dragged onto the panel, on a system with no Drag Manager

`panel.py --drop`, on **System 6.0.8 at the 1 MB floor**. The only run
here that reaches the panel's loading path without Standard File: it opens
a Finder window on the disk holding the images, drags one out of it, and
lets go over the Control Panel behind it.

There is no Drag Manager on that machine and the Finder is dragging
nothing. `mac/mm_drag.S` patches `_HFSDispatch` and `_FindWindow`, works
out which file the press landed on, holds the mouse itself, and hands the
panel a volume, a directory and a name — which is what `load_file` takes,
so the row it makes is the row the Load button makes.

| | System 6.0.8, 1 MB |
|---|---|
| the press is taken from the Finder, which never moves the icon | ✓ |
| the window the press was in is resolved to its folder | ✓ |
| the file under the pointer is identified from the catalog | ✓ |
| the drop lands on the panel's own window, which is BEHIND the Finder's | ✓ |
| a row appears, and the image file's locked bit is set by the load | ✓ |
| that row mounts, and the volume appears on the desktop | ✓ |
| the Finder opens the volume and lists what is inside it | ✓ |
| the existing `panel.py` sequence still passes with the patch installed | ✓ |

The drop is made into a window that is **not frontmost**, which is what a
drop is, and it works because a Control Panel desk accessory keeps
receiving null events while the Finder has the front. What the panel does
with them is `mmd_idle` and `mmd_take_drop`, once per null.

Two things this run found, both ours and both fixed or written down:
opening a **volume's** window asks the File Manager nothing, so the rule
that watches the trap for the folder could never answer for a disk window
(`MACOS-NOTES.md`); and the Finder lays a window out its own way whatever
`fdLocation` says, so the harness places its icons by dragging them —
before the panel exists, or the sender takes that drag too.

System 7.0.1 has no Drag Manager either and should behave the same;
nothing has driven the mouse there.

*Run again when the panel's slot became a six-deep queue* (M60, +882
bytes of cdev): the same sequence, the same machine, the same 1 MB. The
sender carries one file per drag whatever the queue can hold — the file
it picks up is the one under the press — so what this run says is that
the door it comes in by is unchanged and that the cdev still fits, which
is what decision 34 asks of anything that has grown.

### The same drag, through the system's own Drag Manager

`tools/bii/panel.py --drop`, **Mac OS 8.1 on a Quadra 650**. The same
gesture as above and none of the same code: 8.1 has a Drag Manager, so
`mmd_install` stood aside from the trap patches, registered a tracking
handler and a receive handler on the panel's window, and left the Finder
to do the sending.

| | Mac OS 8.1, Quadra 650 |
|---|---|
| the Finder drags the icon, and our patches are not installed at all | ✓ |
| the drop is delivered to the panel's window, which is BEHIND the Finder's | ✓ |
| `flavorTypeHFS` gives an FSSpec, and it loads through `load_file` | ✓ |
| a row appears, and the image file's locked bit is set by the load | ✓ |
| that row mounts, and the volume appears on the desktop | ✓ |
| the Finder opens the volume and lists what is inside it | ✓ |

### TWO files in one drag

`tools/bii/panel.py --drop-many`, **Mac OS 8.1 on a Quadra 650**. Two
images on the test volume, both selected — a click and a shift-click —
and dragged onto the panel in one gesture. A drag of more than one file
used to be refused whole, because the panel had a slot; it has a queue
now, six deep, which is the list's own capacity.

| | Mac OS 8.1, Quadra 650 |
|---|---|
| the Finder's drag carries both items, and the receive handler takes both | ✓ |
| **two** rows appear, each with its own name and its own description | ✓ |
| the second one is the selected one, which is the one just loaded | ✓ |
| clicking row 0 selects it — a row the drag made is a row like any other | ✓ |
| that row mounts, and the Finder opens the volume and lists what is in it | ✓ |

The photographs are `panel81many-04-two-selected.png` (both icons
darkened, before the drag), `-06-panel-in-front.png` (both rows,
`A Test.img` and `B Test.img`, each "Raw image, HFS, 800K") and
`-09-volume-window.png` (`Test Volume` open, the panel behind it reading
**Unmount**).

*What this run does not exercise* is the queue overflowing or the list
filling up part-way through a drag: both are refusals, one in the Drag
Manager's idiom (the icons fly back) and one in a box with a number in
it, and driving them needs six images and a full list.

**Both doors end in the same call**, so what the panel does with a drop
is the same everywhere and only how the drop arrives differs.

| | System 6.0.8, 1 MB | Mac OS 8.1 | Mac OS 9.2.2 |
|---|---|---|---|
| `Gestalt('drag')` | absent | present | present |
| which door | the sender, two trap patches | the system's Drag Manager | the system's Drag Manager |
| a file dragged onto the panel loads | ✓ | ✓ | not driven by mouse |
| SEVERAL files in one drag load | one per drag, by design | ✓ | not driven by mouse |
| the panel opens, loads and mounts with the handlers installed | ✓ | ✓ | ✓ |

The 9.2.2 cell is an install rather than a drag, and it is worth having on
its own: that is the tier where a control panel is **its own process** and
the Drag Manager is a different implementation, so it is where registering
a handler could have gone wrong without anything else changing.

*What no photograph here shows:* `ShowDragHilite` on entering the window.
A still taken after the drop cannot catch it, so it is the one part of
this whose failure would be silent — every other part of a drag that went
wrong is loud, and this one would simply not light up.

### The list surviving the panel being closed

`panel.py --survive`, on **System 6.0.8 at the 1 MB floor** — which is
where it has to run, because that machine mounts one volume at a time
(decision 40) and so five of the panel's six rows can only ever be
images that are loaded and not mounted. Two images loaded, the **second**
one mounted, the Control Panel closed, and opened again.

| | System 6.0.8, 1 MB |
|---|---|
| both rows are back after the panel is closed and reopened | ✓ |
| the row that is only LOADED is back at all | ✓ `A Test.img` / `Raw image, HFS, 800K` |
| the MOUNTED row carries its own name, not `(volume)` | ✓ `B Test.img` / `Disk Copy 4.2, HFS, 800K` |
| the volume is matched to the row it was mounted from, not to row 0 | ✓ |
| the mounted row: Unmount, and Unload grey | ✓ |
| the loaded row: Mount, and Unload live | ✓ |
| the driver's log: one `loaded` event per change, and no more | ✓ `loaded 1`, `loaded 2` (written by the panel — `mm_mac_log_note`) |
| mount slots `.MacMount` took at Open, with the list in its block | **1** |
| the machine is still running afterwards | ✓ |

**The second image is the mounted one on purpose.** A panel that restored
the list but attached the volume to whichever row came first would show
it in row 0, and every other cell here would still be green. The row is
found by comparing the file's catalog node ID and its volume against the
image file the driver hands back for that drive — numbers, not names
(decisions 37 and 41).

### Every tier, with the panel closed and opened again

The same sequence on all four, reached a different way on every one —
which is the point: one panel, one layout, four machines that place and
drive it differently.

| | System 6.0.8, Plus, 1 MB | System 7.0.1, 4 MB | Mac OS 8.1, Quadra 650 | Mac OS 9.2.2, G4 |
|---|---|---|---|---|
| two images loaded | ✓ | ✓ | ✓ | ✓ |
| volumes mounted at once | 1 (the heap's answer) | 2 | 1 | 1 |
| the panel closed and opened again | ✓ | ✓ | ✓ | ✓ |
| both rows back, with their own names | ✓ | ✓ | ✓ | ✓ |
| the volume on the row its image came from | ✓ | ✓ | ✓ | ✓ |
| the mounted row reads `Mounted.` and is not re-read | ✓ | ✓ | ✓ | ✓ |
| the loaded row is described and mountable | ✓ | ✓ | ✓ | ✓ |
| how the panel is reopened | Apple menu → folder | Apple menu → folder | Apple menu → **hierarchical submenu** | desktop click and **keyboard** |

`tools/vmac/panel.py --survive`, the same `--system 7`,
`tools/bii/panel.py --survive`, `tools/qemu/panel.py --survive`.

**The last row of that table is most of the work.** Mac OS 8.1 puts
Control Panels in a hierarchical submenu, so the reopen is a two-stage
menu drag; Mac OS 9.2.2 cannot use a menu at all — `point` corrects
itself by looking at the screen and a menu is what changed, so a release
aimed at a measured item landed in the opposite corner — and is driven by
type-ahead and Command-O off a copy of the cdev at the volume root.
Every coordinate in both was read off a photograph the run took with the
menu held open, and two of them were wrong the first time.

**And 9.2.2 found a defect no other tier could.** A control panel there
is its own process, so closing the panel closes the image file and the
reference number the driver carries is dead when the next panel asks
about it — the volume came back as a nameless adopted row beside the row
its image was loaded from. The driver carries the image's identity now
and matches on that. `MACOS-NOTES.md` has the measurement, `r46 f0 v0`
beside `want f4191 v-1`, and `OPEN_ITEMS.md` §2.11 has the part that
cannot be fixed with it.

### System 7.0.1 with BOTH volumes mounted

`panel.py --survive --system 7` mounts both images, because that machine
has heap for both, and reopens the panel. It works, and getting there
cost the one platform fact this milestone produced: **re-reading an image
file while its own volume is mounted through us stops the machine.**

Four builds, same sequence, same machine, screen marks off (they hide it
— see below):

| | runs | bombed |
|---|---|---|
| the capture inside `initDev`, as M57 first wrote it | 7 | 4 |
| the same capture, moved to the first null event | 3 | 1 |
| no capture at all | 5 | 0 |
| **capture for unmounted rows only — what ships** | **6** | **0** |

**The second row is the result, not the fourth.** Moving the capture did
not help, which is what ruled out where it runs and how deep the stack is
when it runs, and left only the capture itself. The fourth row is the
minimal thing that follows: capture the rows whose volumes are down.

**And the marks could never have caught it.** A build with them compiled
in — 190 bytes and twelve call sites — went 7 runs without a bomb against
4-in-7 without. So the fault moves when the code moves, the diagnosis had
to come from ablation, and anything added to watch it changes it.
`MACOS-NOTES.md` has that as a warning for whoever looks next.

**What the reopened panel shows**, both volumes up: each row with its own
file name, each volume matched to the row its image was loaded from, and
"Mounted." where the description goes until the volume is put away.
Matching is by file number through the driver's own reference number, so
one mount cannot be right by accident and two cannot be swapped.

*Two things were also fixed on the way and are not this bug:* `reconcile`
could measure text from a null event with no port set, and the loaded
list was copied through 456-byte arrays on the stack of a code resource,
underneath the deepest call chain in the program. Both are gone.

### The panel can now say where it stopped

`mm_cdev_mark` in `mac/mm_cdev.c`, built with
`make cdev MAC_DEFS=-DMM_CDEV_SCREEN_MARKS=1`, paints a block up the left
edge of the screen at each point the panel passes; `tools/vmac/marks.py`
reads the column back off a photograph. A bomb alert is a centred window
over a desktop that is not redrawn, so the column survives the machine
stopping — which is the whole point, and which nothing on the panel side
could do before.

Read on a healthy reopen of two images with two volumes up, System 7.0.1:

| | |
|---|---|
| marks present | 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13 |
| marks missing | 7 and 14 — the third image and the third drive, neither of which exists |

That is every point on the path, which is what makes a gap in it mean
something.

**The log's two `loaded` events are a measurement of their own.** There
is no third: the reopened panel dropped nothing and had nothing to build,
so it wrote nothing back. A restored entry that no longer named the file
it was made from, or a volume with no row to match, would have shown up
there.

*Sizes, at the floor, because a resident structure grew (decision 34):*
`.MacMount`'s state block went 5656 → 6120 bytes with one mount slot,
its code 5685 → 5707 — twenty-two bytes, because the panel reaches the
list directly and the driver has no code to write for it — and the cdev's
code 36480 → 38740. It still took its mount slot at Open on a 1 MB Plus
with the Finder resident, which is the number that decides whether the
room was there.

And **Install**, which mounts nothing either and is not about an image at
all: `panel.py --install`, on **System 6.0.8 at the 1 MB floor** and on
**System 7.0.1 at 4 MB**. The other volume holds Apple's three File
Access files instead of disk images — the disk a user would be holding —
and the panel finds them there and copies them into where that system
keeps extensions.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| **one click, and no box and no Standard File** | ✓ | ✓ |
| the panel says **"Installed. Restart to use them."** | ✓ | ✓ |
| all three are where that system keeps them afterwards | ✓ System Folder | ✓ Extensions |
| each with the type, creator and resource fork the source had | ✓ | ✓ |

**The first row is the run.** The three files are on a mounted volume, so
the panel walks the volumes, finds the folder that holds all three, and
copies them — the photograph after the click is the panel already saying
"Installed. Restart to use them.", with nothing in between. What the
button used to do was put up a box naming three files and hand the user
to Standard File to go and find them.

**The second system is what made the fourth row two answers rather than
one.** Where the files go is `extfs_destination` in `mac/mm_mac.c`, and
it asks whether `_FindFolder` is there rather than what the system
version is: System 6 falls through to `SysEnvirons` and the files land
loose in the System Folder, System 7 gets an Extensions folder back and
they land in it, beside AppleShare and Speech Manager. One code path and
no version test — but until this run only one of its two branches had
ever executed, and a branch nothing has run is not a branch that works.

**And the disk the scan has to refuse**, which is the only run that sees
the box at all: `panel.py --install --by-hand` on System 6.0.8 at 1 MB
puts **two** of the three files on the volume. Two is not the set, so the
folder is refused, and being refused is what puts the box on the screen.

| | System 6.0.8, 1 MB |
|---|---|
| the box appears at all, the scan having found nothing | ✓ |
| it names the three files and the disk they come on | ✓ |
| Cancel and **Choose…**, and Choose… opens Standard File | ✓ |
| the panel says **"Only some were there. Restart, then find the rest."** | ✓ |
| both files are in the System Folder afterwards, with their forks | ✓ |

The box is photographed whole: three files named, the disk named —
"Macintosh CD-ROM Setup", which is the volume label of the image
`tools/vmac/setup.sh` fetches, read off it — and the sentence that says
MacMount will find them. Its first version was two lines short and ended
"then find any file", with "on it." on a line that was never drawn, which
is why both of its text items have more lines than the text needs.

That run is also the only one that reaches the partial outcome, and the
check at the end of it holds the copy to **what was on the source disk**
rather than to three, so a run that lost a file some other way fails
rather than passes.

The last two rows are read off the boot disk image with `hdir` after the
Shut Down that flushed it — `System Folder` on System 6, `System
Folder:Extensions` on System 7, both listed whole in the run's output — and compared against the *source* volume
rather than against numbers written down here: type INIT, creator ufox
and 34692 bytes of resource fork for Foreign File Access, type thng and
17699 and 18089 for the two modules, data forks empty. A copy that lost the resource fork or the type would leave three
files the Finder draws and the system loads nothing out of — the failure
this checks for, and not one a photograph can show.

**And then the run that says they work.** `panel.py --reuse-boot` starts
the machine again on the disk the install wrote — which is the restart,
Mini vMac having ejected its images on a Restart inside a run
(`MACOS-NOTES.md`) — and mounts `iso_basic.iso` from the panel:

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the image is identified: "Raw image, ISO 9660, 46K" | ✓ | ✓ |
| Mount puts `MACMOUNT TEST` on the desktop | ✓ | ✓ drive 7 |
| the Finder opens it: 2 items, `README.TXT`, `DATA.BIN`, 46K in disk | ✓ | ✓ |

**That is the same image, on the same machine, that the machine refused
two runs earlier** — `-57` on System 6.0.8 and `-58` on System 7.0.1,
which are the two numbers the sections above have for a system with no
translator — and what changed in between is three files copied by
clicking a button in the panel. Nothing of Apple's is in this
repository: the run supplies them out of `vmac/extfs/`, which
`tools/vmac/setup.sh` fetched, exactly as a user supplies their own disk.

And Load and Unload, which mount nothing — `panel.py --unload`, a run of
its own because the frame worth having is the one no other run reaches
without closing the Control Panel.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| Load takes an image up, and the panel describes it | ✓ | ✓ |
| loading ticks the read-only box | ✓ | ✓ |
| Unload puts it down: no image, Mount and Unload greyed | ✓ | ✓ |
| **the file's catalog says `filFlags 0x01` afterwards** | ✓ | ✓ |

And the sequence the panel *recommends*, end to end — `panel.py
--getinfo`: load an image, unlock it in the Finder's own Get Info, come
back to the panel. This is what says the panel asks the machine rather
than remembering, and it is also the only place in this tier where
something other than MacMount says MacMount locked the file.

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
else.

The last row is the one with none of MacMount in it. The panel's checkbox
is drawn from our own `PBHGetFInfo`; that row is the file's catalog
record read straight out of the host's copy of the disk image, after a
Shut Down, which is what flushes it — `file_flags` in
`tools/vmac/hfsvol.py`. It says both halves of decision 35 at once: that
loading really locked the file on disk, and that unloading did not unlock
it.

**Five of those System 7 cells said ✓ for two milestones without ever
having been run, and this document said they had been.** Nothing about
MacMount changed: the harness's System 7 close box was three pixels above
the actual box, so closing the panel merely activated it, and every step
after that clicked at coordinates belonging to a window that was no
longer in front — the Control Panels folder, which covers the panel's
buttons exactly. The clicks went to the Finder, and the photographs
showed a panel that had not changed, which looks identical to a panel
that was asked to do nothing.

It surfaced only because a step was added *after* the last one. A wrong
coordinate in the final step of a sequence has nothing behind it to fail,
which is worth remembering the next time a sequence grows: the new step
tests the old ones.

And the panel a user actually has in front of them — `panel.py
--reactivate`, on **System 6.0.8 at the 1 MB floor** and System 7.0.1.
One cdev instance goes through the whole of a mount and a teardown and is
brought back to the front at each end of it. Every run above reaches the
desktop by *closing* the Control Panel, so the panel it photographs
afterwards is a fresh cdev that remembers nothing — the one decision 28
promises, and not the one both defects in `PROGRESS.md` M30 lived in.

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

The two bold rows are the two defects of M30, which were found on Mac OS
8.1 and were on the Plus all along — invisible because nothing here had
ever kept one instance across a mount. `chose` is still true in that
frame and the image has been let go, which is the state that drew "OK"
where a description of an image belongs, and a ticked Read-only box
beside no image at all.

**The panel does not need to be activated to notice**, which the run
photographed rather than assumed. It was frontmost when the volume went,
so the drive and volume queues are walked on a null event and the frame
taken straight after the Trash already says "No image loaded." — the
`nulDev`/`activDev` pair in `mac/mm_cdev.c`, with the cheap half doing
the work. The activation frame is the one after it, and it agrees.

**Two harness facts came out of it, and both are the kind that photograph
as a pass.** A click on the empty desktop deactivates the panel on
neither system: under System 6 the Control Panel desk accessory keeps the
front, and under System 7 the panel's window is a Finder window, so the
desktop is already the same layer. The photograph after such a click is
indistinguishable from a reactivation — so what deactivates it here is a
Finder window *over* it, which is what `--getinfo` was already using. And
`VOLUME_CLOSE` said (37, 72) for both systems: System 7 opens that window
thirty-six pixels higher, so every System 7 run had been clicking in the
list area and closing nothing. Harmless where it had run — the volume's
icon on the desktop is clear of the window either way, so the drag to the
Trash went over the top of a window that should not have been there — and
not harmless here, where that window covers the panel's title bar.
Measured off `panel-sys7-reactivate-11-volume-window.png`, corrected, and
the System 7 mount run re-run on it.

And the image **file** being let go — `panel.py --delete-image`, on
System 6.0.8 at the 1 MB floor and System 7.0.1. The same mount and
teardown as above, and then the Finder is asked to delete the image file
itself. Classic Mac OS refuses to delete a file anything still has open,
so this is the only gesture that separates "the driver gave the reference
number back" — which is a number, and was all that had been measured —
from "the file is closed".

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the panel is left open behind all of it | ✓ | ✓ |
| Get Info unticks the Locked bit the load set | ✓ | ✓ |
| the image file drags out of its window into the Trash | ✓ | ✓ |
| Empty Trash asks first | no | yes — "800K of disk space" |
| **the Finder deletes it, so nothing had it open** | ✓ | ✓ |
| the volume's free space grows by the image's 800K | 1,532K → 2,332K | 1.4 MB → 2.2 MB |
| **and the file is gone from the volume's catalog on the host** | ✓ | ✓ |

The last row is the one with none of MacMount in it, and it is not the
one above by another route: a Finder that refused would leave a dialog on
the screen, and a dialog nobody clicked photographs much like a Trash
that emptied. The catalog is read off the host's copy of the disk after
the Shut Down that flushed it.

The panel is deliberately still open when the file is deleted. Closing it
also closes the image (`closeDev` with nothing mounted), and a run that
closed the panel first would be asking a much weaker question — what is
being checked is that the panel lets the file go when the *mount* goes,
which is `collect_orphan` and `forget_image` on the null event.

Two things about the harness came out of this one as well. System 6's
Finder empties the Trash without asking and System 7's asks — the
ellipsis on the menu item is what says which — and the first coordinate
for that dialog's OK button was eleven pixels low, which photographed as
the dialog still standing rather than as nothing at all. And a System 7
Finder leaves two *directories* behind on a volume it has emptied the
Trash on, "Trash" and "Desktop Folder", which `hdir` prints with six
fields where `list_files` splits eight; the check reads the raw listing
instead, and `list_files` is left alone because it only ever runs on a
volume the harness has just built.

**Unmount is not the same on the two systems, and that is the Finder.**
A System 6 Finder holds a mounted volume's desktop file open, so
`PBUnmountVol` is `fBsyErr` and the Trash is the gesture that works. A
System 7 Finder does not hold this volume at all: the panel's Unmount
succeeds, the volume goes, and the Finder takes the icon off the desktop
by itself. Same machine, same driver, same volume — only the System
changed. `MACOS-NOTES.md` has it.

**And so the Trash happens at a different point in the run**, which is
what those cells needed. On System 6 it unmounts the first volume,
because the panel's Unmount was refused; on System 7 the panel's Unmount
has already succeeded by then, so the sequence mounts the second image
and drags *that* one. Same step, same code, at the point each Finder
makes possible.

**What the Trash leaves behind is not the same either, and this document
had it backwards.** The drag unmounts the volume on both systems. On
System 6 an eject control call follows and the driver takes its own drive
queue entry out: the panel photographed next says "Choose a disk image to
mount", and the saved log has `eject 7 0` and `unmount 7 0` with nothing
but the drag between them and the second mount. On System 7 nothing
reaches the driver at all — the log has no such pair — and drive 7
survives with no volume on it.

That is the state the panel is built for and had never been photographed
in: it says **"Drive 7 is left over with no volume. Unmount it."**, with
Choose disabled and Unmount enabled, and pressing Unmount clears it —
`eject 7 0`, `unmount 7 0` at the end of the System 7 log, and a panel
that offers to choose an image again. The button's one remaining purpose,
finally pressed in the state it exists for.

`MACOS-NOTES.md` and `driver/mm_drvr.c` both said the System 6 Finder
never issues an eject and that the entry is always left behind. That
reading was taken before the harness gave its fixtures a desktop file, and
it survived because only one system ever reached the row. Both are
corrected; `PROGRESS.md` M18 has the whole of it.

Three of the remaining rows are results rather than features.

**One `nrct` rectangle serves every system**, and it is the System 6 one.
System 6 draws a cdev's items at their `DITL` coordinates inside the
Control Panel's own window, so they must start at x=87 to clear the icon
list; System 7 gives the panel a window of its own sized from the `nrct`
and translates the items by it, so the same 87 becomes the window's left
edge. Four origins measured — 6, 7, 7.5 and 8.1 — and the panel draws
correctly on 9.2.2 as well (see above). `CLAUDE.md`'s "design for the
System 6 panel rectangle, never the reverse" is now a result rather than
an intention.

**Unmount from the panel is refused whenever the Finder is running**, and
that is not a defect in the button. The Finder holds a mounted volume's
desktop file open, so `PBUnmountVol` is `fBsyErr` and closing the volume's
windows does not change it. Dragging the volume to the Trash is the
gesture that works — which is the one decision 16 asks for — and the
panel's message says so rather than stopping at the refusal.

### Which images have been mounted by clicking

Every one of these is System 6.0.8 at the 1 MB floor, with the Finder and
the Control Panel desk accessory in memory beside the panel. The first
three runs mount the first image, drag it to the Trash, and then mount the
second in the slot it left — the driver has one, so the second column is
the question of whether the slot comes back. The rest stop once the
Finder has opened the volume, or once the panel has reported a refusal,
because the slot question is answered above and what they add is a
container.

| run | mounted first | mounted second | photographs |
|---|---|---|---|
| contiguous | `hfs_800k.img`, raw HFS, 1 piece | `dc42_800k.image`, Disk Copy 4.2, 1 piece | `panel-sys6-*` |
| fragmented | the same, **7 pieces** | the same, **7 pieces** | `panel-sys6-frag-*` |
| fragmented, deep tree | the same, **25 pieces** | the same, **26 pieces** | `panel-sys6-frag-deep-*` |
| too fragmented to mount | `hfs_800k.img` in **80 pieces** — "Image file is too fragmented to mount" | — | `panel-sys6-frag-toomany-*` |
| a CD track | `cd_mode1_2352.bin` — identified, refused `-57` | — | `panel-sys6-cdmode12352-*` |
| a 1.4 MB floppy | `hfs_1440k.img`, raw HFS | — | `panel-sys6-hfs1440k-*` |
| a partition map | `apm_hfs.img`, the HFS partition | — | `panel-sys6-apmhfs-*` |
| an ISO 9660 volume | `iso_basic.iso` — identified, refused `-57`, **"Install Apple's Foreign File Access and its modules."**, and the driver's log under it | — | `panel-sys6-isobasiciso-*` |
| an MFS volume | `mfs_400k.img`, and the Finder opened it | — | `panel-sys6-mfs400k-*` |
| a MacBinary wrapper | `macbin_hfs_800k.bin`, and the Finder opened it | — | `panel-sys6-macbinhfs800k-*` |
| tagged sectors | `tag524_800k.img`, mounted read-only on drive 7 | — | `panel-sys6-tag524800k-*` |
| a named refusal | `dart_800k.dart` — "DART: compressed, cannot be mounted" | — | `panel-sys6-dart800k-*` |
| a mixed-mode disc, by its sheet | `cd_mixed_2352.cue`, which mounts `cd_mixed_2352.bin` — "2352-byte CD track, ISO 9660, 46K" and "Tracks: 1 data, 2-3 audio, 0:02" | — | `panel-sys6-cdmixed2352cue-*` |
| the same disc, without its sheet | `cd_mixed_2352.bin` — 646K, the audio counted in, "Tracks: unknown (choose the .cue file)" | — | `panel-sys6-cdmixed2352bin-*` |
| the same disc, sheet found beside it | `cd_mixed_2352.bin` picked alone, `cd_mixed_2352.cue` in the folder — "46K" and "Tracks: 1 data, 2-3 audio, 0:02" | — | `panel-sys6-cdmixed2352bin-sheet-*` |
| a disc ripped one file per track | `cd_split_data.cue`, which mounts `cd_split_data.bin` — "Tracks: 1 data, 2-3 audio elsewhere" | — | `panel-sys6-cdsplitdatacue-*` |
| a sheet whose image is not there | `cd_mixed_2352.cue` alone — "Cue sheet: its disc image is not here" | — | `panel-sys6-cdmixed2352cue-noimage-*` |
| **a real 1995 floppy image** | `fixtures/real/Lineshare3.2.image.bin` — "MacBinary, Raw image, HFS, 800K", mounted, and the Finder opened `LineShare 3.2`: 12 items, 534K in disk, 233K available, padlocked | — | `panel-sys6-Lineshare32imagebin-*` |
| **a real StuffIt archive** | `fixtures/real/SerialNumbersV2.0.sit.bin` — "StuffIt archive, not a disk image. Nothing was loaded." | — | `panel-sys6-SerialNumbersV20sitbin-*` |
| **a real Apple `.dmg`** | `fixtures/real/RealZoomosx12.dmg` — "Apple .dmg: compressed, not supported. Nothing was loaded." | — | `panel-sys6-RealZoomosx12dmg-*` |
| **a real 1986 MFS disk** | `fixtures/real/BCSUtilities3.image` — a real Disk Copy 4.2 file, tags and all, round a real MFS volume: mounted, and the Finder opened `BCS•Utilities 3`, 11 items, 382K in disk, 9K available, padlocked | — | `panel-sys6-BCSUtilities3image-*` |

The panel calls the first of those two "MacBinary, Raw image, HFS, 800K"
and the second "524-byte tagged sectors, HFS, 800K" — the wrapper and the
container are two facts and are shown as two, because they are.

**The last four rows are the first files in front of the panel that this
repository did not write.** Everything above them is a fixture
`tools/make_fixtures.py` builds, which proves the panel agrees with our
own idea of a format; these are files other people's software produced —
`tools/get_real_samples.py` fetches them by URL and SHA-256 into
`fixtures/real/`, uncommitted, so a machine without them cannot run these
four. Every one of them behaved on the first run.

The mount is the one worth stating in full: a **DiskDup+ MacBinary
wrapper written in 1995** around a real 800K HFS distribution floppy,
`--no-prime`, so **not one byte of it was touched by anything here** —
the Desktop file its Finder needs was already on it, put there in 1995.
The panel read the wrapper and the container as two facts, mounted it,
and a System 6.0.8 Finder at the 1 MB floor listed what is inside.

**And the fourth answers two questions at once.** `BCSUtilities3.image` is
a Boston Computer Society user-group disk from the middle eighties, and
both halves of it had only ever been checked against this repository's own
handwriting: the container, because `make_fixtures.py` writes the tagged
Disk Copy images and puts the 12 bytes per sector where we think they go,
and the file system, because **nothing on Linux writes MFS at all** — so
`mfs_400k.img` is built from the format as documented, and "MFS mounts"
has meant "the MFS volume we can write mounts" (`OPEN_ITEMS.md` §2.9).

It reads correctly on the host — 84-byte header, 409600 bytes of data,
9600 of tags, volume `BCS\xA5Utilities 3`, `tests/unit_detect.c` — and it
mounts on a Macintosh Plus at the 1 MB floor, `--no-prime`, with its own
`DeskTop` file from about 1986 still on it. The Finder lists FEdit 3.21,
DiskCat, File Converter and four folders, and the volume comes up under
the custom icon somebody drew for it in 1986. The tag arithmetic and the
MFS reader now agree with software that has never heard of this project.

*And it found something.* The two refusals used to read "StuffIt archive,
not a disk image Nothing was loaded." — two sentences with no full stop
between them, because the refusal texts are phrases and the panel put a
sentence after one. `pstop` in `mac/mm_cdev.c`; the photographs above are
of the fixed build, and the first pair are what said so.

**The panel reads the driver's log now, and the ISO row is where it
shows.** A refused mount is the one failure `.MacMount` had a hand in, so
the last few things it logged go in the box under the sentence and the
path — `OPEN_ITEMS.md` §2.7, whose "nothing reads the log from the
control panel" this closes. On a Macintosh Plus at the 1 MB floor:

    The system refused: error -57. Install Apple's Foreign File Access
    and its modules.
    Path: extents + Device Manager, 2K buffer, async
    Driver: mount 7 92; readnow 2 0; unmount 7 0

**And those three events are an answer, not decoration.** The driver put
a drive queue entry up (`mount 7`), the File Manager read **one block**
through it — block 2, the master directory block — and refused the volume
on what it found there, and the teardown followed. That is `-57`
(`noMacDskErr`, "this is not a Macintosh disk") shown to be a decision
about block 2's contents rather than a failure to read anything, and
until now it took MMLog and a second launch to see it.

It costs **938 bytes** of cdev — measured, because a cdev's code is loaded
into the System 6 system heap and decision 39's rule covers code as well
as resident structures — and the run above is at the 1 MB floor with the
Finder resident, which is what that rule asks for. `.MacMount` did not
move.

The box it appears in is a second alert, taller by one field, and the
panel picks between the two when it speaks: a box sized for a log is the
wrong size for every message that has none, and most messages have none.

The tagged one is `--no-prime`, so its Finder meets a read-only volume
with no desktop file and says "please unlock the disk and try again":
that is the System 6 behaviour `README.md` describes and not a fault of the
mount, which had already happened — "Mounted read-only on drive 7" is on
the panel behind the alert. Priming it would mean handing Mini vMac a
floppy whose sectors are 524 bytes, which is not a floppy it will take.

And with Apple's Foreign File Access installed, where the two refusals
above become volumes. `--until open`, because the slot question is
answered above and what these add is a file system:

| run | mounted | what the Finder shows | photographs |
|---|---|---|---|
| an ISO 9660 volume | `iso_basic.iso`, on drive 7 | `MACMOUNT TEST`, 2 items, `README.TXT` and `DATA.BIN`, 46K in disk, padlocked | `panel-sys6-isobasic-extfs-*` |
| a CD track | `cd_mode1_2352.bin`, on drive 7 | the same | `panel-sys6-cdmode12352-extfs-*` |
| a data track 225 sectors in | `cd_audiofirst_2352.cue`, which mounts the `.bin` it names, on drive 7 | the same | `panel-sys6-cdaudiofirst2352cue-extfs-*` |
| a sheet found rather than picked | `cd_mixed_2352.bin` alone — mounted, 46K, Finder lists `README.TXT` and `DATA.BIN` | the same | `panel-sys6-cdmixed2352bin-sheet-extfs-*` |
| the same, a one-track disc | `cd_mode1_2352.bin` alone, `cd_mode1_2352.cue` beside it | the same | `panel-sys6-cdmode12352bin-sheet-extfs-*` |
| System 7.0.1 | `iso_basic.iso`, 4 MB | the same | `panel-sys7-isobasic-extfs-*` |
| System 7.0.1, mixed-mode | `cd_mixed_2352.cue`, 4 MB | the same | `panel-sys7-cdmixed2352cue-extfs-*` |
| a High Sierra volume | `hs_basic.iso`, on drive 7 | `MACMOUNT TEST`, 2 items, `README.TXT` and `DATA.BIN`, 46K in disk, padlocked | `panel-sys6-hsbasiciso-extfs-*` |
| a forty-track soundtrack, by its sheet | `cd_manytracks.cue`, which mounts `cd_manytracks_data.bin`, on drive 7 | `MACMOUNT TEST`, 2 items, 46K in disk | `panel-sys6-cdmanytrackscue-extfs-*` |

The panel calls the second one "2352-byte CD track, ISO 9660, 46K",
volume `MACMOUNT TEST`, and then "Mounted read-only on drive 7" — the
same panel, the same sentence, for a CD image and for an 800K floppy
image, which is the uniformity the product is.

**The High Sierra row was a "damaged disk" alert until the path table in
its fixture was written the way a real disc writes one.** It is here as a
volume like the others now, and what was in between — an instrument that
prints the blocks the file system asked for, and a real 1990 disc read
through range requests — is in the probe section above.

**The two refusal rows above were photographed before the ISO fixtures
gained their path tables**, so the size in those photographs is 42K where
it is 46K here. The refusal itself is unchanged and is re-measured in the
probe tier with the current fixture — `-57`, `noMacDskErr`, on a machine
with nothing installed to claim the volume.

**Both mounts in a run land on drive 7.** That number is the result, not
the mount: one slot, given up when the *Finder* took the first volume away
behind the panel's back, and reused. A second slot quietly allocated would
say 8.

**The panel says "7 pieces", so the extents overflow B-tree is walked with
a Finder in memory.** Three runs come out of the file control block and
four out of the tree, at the 1 MB floor, which is the one thing the probe
tiers cannot ask: they are the boot shell with no Finder and no Control
Panel beside them. The Disk Copy image in seven pieces is the hardest of
these — six of its volume blocks are assembled from two places on the disk
each, and its payload starts 84 bytes into the file so every block goes
through the bounce buffer — and the Finder reads a file back out of it.

**The deep-tree row is 25 and 26 pieces out of a two-level tree**, and
the depth is the point rather than the piece count: the ordinary
fragmented volume's extents overflow tree is one leaf, so its root *is*
that leaf and the descent through index nodes never runs. Five more
fragmented files on the volume fill the leaf and force an index node
above it. Both images mount by clicking, the Finder opens the second and
lists `Read Me` in it, at the 1 MB floor.

**And the row under it is the same number from the other side.** Eleven-
kilobyte holes put the 800K image in 80 runs, `MM_MAX_EXTENTS` is 64, and
what the panel does is say "Image file is too fragmented to mount" with
Mount disabled and `Volume: (none)`. That refusal is decision 19 — a
capture that cannot be complete refuses by name rather than mounting a
short volume — and until this run it had never happened anywhere but the
host. `panel.py --too-fragmented` reads the constant out of
`include/macmount.h` and checks the image really exceeded it, so the run
cannot quietly become a mount when the constant next moves.

**The CD track is identified and refused, and both halves are the point.**
The file is called `A Test.img` on the volume and the panel calls it a
"2352-byte CD track, ISO 9660, 42K" with the volume name `MACMOUNT TEST`
read out of the image, which is detection by content demonstrated through
the interface rather than in the core. Then Mount says "The system
refused: error -57" — `noMacDskErr`, which is what a machine with no
translator installed says, reported by number instead of nothing
happening.

**A 1.4 MB image mounts, and it had never run anywhere before.** Not on a
Macintosh and not in the probe tiers either — `hfs_1440k.img` was the one
fixture no tier touched. The panel identifies it, Mount puts
`Nineteen Char Name!` on the desktop on drive 7, and the Finder opens it
and agrees about the size: "12K in disk, 1,404K available". At the 1 MB
floor, which is the machine with the least room to hold a bigger volume's
structures.

It also found the panel calling it **"1M"**. Whole megabytes only, so
every 1.4 MB floppy image — the commonest thing anybody would mount —
was described as something else. The arithmetic is now `mm_size_text` in
`src/mm_text.c` with `test_log_tail`'s reasoning behind it: in the cdev
the only test would have been a photograph of exactly that image, and in
fifteen milestones nobody had taken one. `PROGRESS.md` M18.

**A partition inside an Apple Partition Map, exposed as a volume, by
clicking.** The panel calls `apm_hfs.img` "Raw image, HFS, 800K, partition
2 of 2" — the container, the file system inside it, and which partition of
how many it will expose, which is detection by content going further than
a format name. It mounts as `Test Volume` and the Finder lists the
`Read Me` inside it.

**A refusal by number, after the image was identified.**
`iso_basic.iso` is described as "Raw image, ISO 9660, 42K" with the volume
name `MACMOUNT TEST` out of the image, and Mount reports "The system
refused: error -57" — `noMacDskErr`, which is what a machine with no
translator installed says; **With Apple's external file system
installed**, below, is the same image after one. Naming the image and
then the error is what makes a refusal actionable; the alternative is a
button that appears not to work.

`mfs_400k.img` was the second one and is not a refusal any more. It is
"Raw image, MFS, 400K", volume `MFS Disk`, "Mounted read-only on drive 7",
and the Finder opens it and lists `Read Me`.

**The sheet found beside the image is decision 30a**, and what makes the
row mean something is the row above it: the same `.bin`, in a folder with
no sheet in it, still says 646K and "Tracks: unknown". Both runs exist
because a lookup that always fired and a lookup that never fired would
photograph identically on the second one alone.

**One run of it failed and did not fail again, and that is recorded
rather than tidied away.** The first attempt at `cd_mixed_2352.bin` with
its sheet, System 6 at the 1 MB floor with Foreign File Access and the
Finder in memory, reported `-108` — `memFullErr` — at the mount. The same
command run again mounted, and so did the smaller `cd_mode1_2352.bin` in
the same configuration; the same disc through the sheet the user picks
mounts there too, and the probe tier at 1 MB has no trouble with it. So
this is not a code path that fails: it is the tightest configuration this
project has — a 1 MB Macintosh Plus holding the Finder, Apple's three
translators, a control panel and a 742K image — running out of heap on
one occasion. Worth knowing before somebody reads a single `-108` as a
bug in the capture.

**The log is the only evidence here that is not a photograph.** MMLog is
launched last, on the driver the run has just been using, and its Save
writes a TEXT file that `tools/vmac/panel.py` copies off the disk image
and prints — so the claim is lines of text rather than pixels somebody
read. System 6.0.8 at 1 MB:

    open -32 0
    mount 7 1600
    readnow 2 0 ... eject 7 0
    ejectbusy 7 -47
    eject 7 0
    unmount 7 0
    mount 7 1600
    readnow 2 0 ...

System 7.0.1 gives the same shape with **no `ejectbusy` line** — the
panel's Unmount is not refused there — and, because its Trash gesture
comes later and tells the driver nothing, an `eject 7 0` / `unmount 7 0`
pair at the very end that is the panel clearing the drive the Finder left
behind:

    ...
    readnow 17 0
    eject 7 0
    unmount 7 0

Four lines that are the same on both systems and mean opposite things: on
System 6 the pair after the reads is the Finder's Trash, and on System 7
it is a button somebody pressed afterwards because the Trash did not.

**The other route is measured too, in the one place that can produce
it.** A Status call is queued, so a driver with a request outstanding
never answers one; `mm_mac_log_read` notices and reads the ring straight
out of `dCtlStorage` instead. `probe.py --defer` leaves `.MacMount`
holding a read the shim has not answered, and the probe asks for the log
at exactly that moment — System 6.0.8 at 1 MB:

    ioResult at once  1        the driver is holding the request
    log direct        1        read from dCtlStorage, not asked
    log bytes         99
    log of ring       2048
    log lines         8

`log direct` is the measurement and `log bytes` is not: had the shim
answered inline the driver would have been idle, the ordinary Status
call would have run, and a positive byte count would have said nothing
about the branch the run exists to exercise.

One thing about it is still unrun, and it is in `OPEN_ITEMS.md` §2.7.
**The ring has never wrapped on a Macintosh** — 224 bytes of 2048 is the
longest log any run has produced — so neither the dropped leading
fragment nor the "showing the last N of M lines" tail has been seen
there; that arithmetic is `mm_log_tail`, in the core, and covered on the
host and under qemu instead.

**Both sides of the name-length boundary, which is decision 15.**
`hfs_maxname.img` is a 27-character HFS name — the longest that is not a
truncation — and it displays whole, mounts, and shows no full-name line.
`iso_longname.iso` is a 32-byte identifier, displays as 27 characters on
the Volume line, and now shows all 32 on the full-name line below it.

That line was **wrong in every photograph from M12 until this run**: a
`StaticText` item wraps, the box was one line tall, and "Full name: "
plus one unbreakable 32-character word wrapped the name onto a line that
was never drawn. The label was there, so the line looked present. Nothing
but an image with a name long enough to truncate would have shown it, and
none had ever been put in front of the panel. `PROGRESS.md` M14.

**"elsewhere" is a re-photograph, not a rewritten caption.** That line
said "in other files" until the track limit became the disc's own
ninety-nine: the numbers in the sentence grew and its longest form ran
past the panel's line, so two words were shortened and this row was run
again rather than edited. `PROGRESS.md` M23.

**Every fixture a user could plausibly point the panel at has now been
clicked on.** What is left unclicked is `hybrid_apm_iso.img`, which the
probe tiers cover, `cd_mode2_2352.bin` and `udf_disc.img`, which are
recognised and refused by name and have no fixture story past that, and
the deliberately malformed ones, which are host tests and have nothing to
show on a screen.

**What the panel needs from the image, and does not supply.** A System 6
Finder cannot create a desktop file on a read-only volume: it alerts and
puts the volume away again, exactly as it does with a real locked floppy.
Every image no Finder has ever written to hits this, which is every fixture
here. `tools/vmac/panel.py` gives the image one to begin with, by handing
it to the emulator as an ordinary writable floppy for a single boot. Mini
vMac will only take a raw image that way, so a Disk Copy 4.2 image has its
payload cut out, primed, and put back with the header's data checksum
corrected. An image made from a real disk already has one. See
`README.md`, "A hand-made image, and the desktop file it has not got".

## Never run anywhere

- **Writing, in this build.** There is no write path in the driver: it
  announces write protection and returns `wPrErr` to everything. Writes
  *have* run — the parked section above is the record of them — but
  nothing in the program as it stands can issue one, so no result about
  writing describes this build.
- **Anything above Mac OS 9.2.2**, which is nothing: 9.2.2 is the last
  classic Mac OS and this project's stated ceiling.
- **System 7.5.5.** 7.5.3 is run, on the same Plus. 7.5.5 ships as an
  updater to be run on a booted machine rather than as a disk, and the
  gap is a patch level.
- **A 68000 above System 7.5.3.** Every tier above it is a 68040 or a
  PowerPC, so "no code is selected by system version" is now shown across
  four systems and "none by machine" across three machines — but never
  both at once past 7.5.3. Mac OS 8.1 will not run on a Macintosh Plus,
  so nothing can close this and nothing needs to.
- **A drag driven by the mouse on System 7.5.3.** That is the lowest
  system with a Drag Manager as standard, so it is the lowest tier where
  the receive handler — rather than our own sender — is what runs. It is
  measured one tier above (Mac OS 8.1, by the mouse, one file and two)
  and one above that (9.2.2, by install rather than by drag), and the
  sender is measured below it. `tools/vmac/panel.py` has no 7.5 tier;
  `probe.py` does, so closing this is a coordinate table rather than a
  question.
- **Real hardware.** Three emulators, no metal.
- **A completion arriving from a real interrupt on a 68000.** The
  interrupt half is measured, on Mac OS 9.2.2 and Apple's `.AppleCD`:
  the request outstanding when `PBReadAsync` returned, 11,093 turns of an
  empty loop, and the answer landing with nothing else running. That is
  in the Mac OS 9 section above, with the run that produced it.

  What no tier can show is that happening on the floor target. Mini vMac
  and Basilisk II complete every host read inside the call — `paths
  inline 11, deferred 0` on the Quadra, its disk emulation behaving
  exactly as Mini vMac's does — so on a 68000 the branch is still reached
  only through `testdrvr/mm_defer.c`, with the probe delivering the
  answer itself from application context. A device that defers on a
  Macintosh Plus is what would close it, and that is metal.

  **How often Mac OS 9 defers is the host's page cache**, and the
  run-by-run numbers are worth keeping because a suite could be written
  against them by mistake. With no shim installed:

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

  Warm, a run showing `deferred 0` has disproved nothing and one showing
  3 cannot be promised. Cold, it is the ordinary path.
- **A real High Sierra disc, mounted.** Ours is a fixture, and the
  layout in it was read off a real one (The PC-SIG Library, Ninth
  Edition, 1990) through range requests rather than by downloading 530 MB
  and putting it in front of the panel. The structures agree; the disc
  itself has never been mounted here.
- **Audio tracks, as anything but a sentence.** They are counted, timed
  and displayed; nothing plays, extracts or maps one, and nothing is
  meant to. `OPEN_ITEMS.md` §1.
- **A cue sheet naming a file with a Macintosh-illegal or over-long
  name.** The sheet's `FILE` is opened as written, less any directory in
  front of it; a name of more than 31 characters, or one carrying a
  colon, cannot exist on an HFS volume and comes back as "its disc image
  is not here". No fixture does this.
- **Multi-session discs.** A cue sheet describes tracks and not sessions,
  and nothing has been in front of a second session's volume descriptor.
- **Installing the modules on Mac OS 8 or 9.** Both branches of
  `extfs_destination` have now run — System 6.0.8 into the System Folder
  and System 7.0.1 into Extensions — and above those there is nothing to
  install, because Mac OS 8.1 and 9 ship all three in the System. So the
  button has never been pressed there, and what it would do is find them
  already present and say so.
- **A UDF disc, refused by name on a machine.** `udf_disc.img` is
  recognised on the host and under qemu; nothing has put it in front of
  the panel, and no real UDF disc has been in front of anything here.
- **A real DART archive**, which is the one a user of these machines is
  most likely to be holding. `tools/get_real_samples.py` fetches three
  files nobody here wrote — a MacBinary wrapper made by DiskDup+ in 1995
  around a real 800K floppy, a real StuffIt 5 archive inside another one,
  and a real UDIF `.dmg` with a genuine `koly` trailer — and all three
  are identified or refused correctly, on the host and under qemu. No
  DART archive reachable on the Internet Archive is a plain file, so that
  refusal is still checked against a header `make_fixtures.py` writes.
  The panel *has* shown the name on a machine — "DART: compressed, cannot
  be mounted", with Mount disabled, on System 6.0.8 at 1 MB — but it was
  that fixture's header it read. `OPEN_ITEMS.md` §2.8.

- **524-byte sectors with the tags after the data**, on a Macintosh. Both
  orders are covered on the host and under qemu; the run on the machine
  is the tag-first one, which is the order the drive delivers.
- **2336-byte sectors (Mode 2 Form 2).** No fixture, no disc, and it is
  Mode 2 / XA territory, which is refused by name on purpose.
- **Writing from the control panel.** The checkbox has never been enabled,
  because `MM_WRITE_IMPLEMENTED` is 0 and there is no write path behind it.
  What the panel displays there is "this version cannot write to images",
  which is the reason that applies.
- **A host volume whose block 2 is not its master directory block.**
  `kMMHostVolume`, which is what a disk driver that did NOT offset per
  partition would produce. Nothing here has one — Apple's `.ATADisk`
  offsets, and every other host disk in these tiers is unpartitioned — so
  the check has only ever passed. It is the guard on an assumption rather
  than a case anybody has met.
- **A BARE `H+` signature in block 2, on a machine.** Drive Setup writes
  HFS+ inside an HFS wrapper, so what a Mac OS 9 disk actually presents
  is `drEmbedSigWord`. A volume with `H+` at offset 0 — one formatted by
  something other than Drive Setup — is covered on the host and by
  nothing else.
- **An HFS+ host volume built here.** The two the probe and the tests
  read are disks a Macintosh made: Drive Setup initialised them and the
  Finder copied the image on, because nothing on Linux writes HFS+. So
  every HFS+ run depends on an artefact that cannot be rebuilt on a
  machine with no emulator on it, which is why `probe.py --host-extended`
  stops with the two commands that make one rather than booting anything.
- **The Trash DRAG on Mac OS 9**, as opposed to Put Away. Both teardown
  callers are run there — the panel's button and the Finder's — but the
  Finder's is asked for with Command-Y, because two attempts at the drag
  landed about twenty-five pixels wide of the Trash and the Finder read
  that as moving the icon. It is the same request and the same teardown;
  what is unexercised is this tier's pointer over a small target, which
  is a fact about the harness rather than about MacMount. The drag itself
  is run on the Plus and on the Quadra.
- **A log ring that has wrapped, on a Macintosh.** 224 bytes of 2048 is
  the longest a run has produced. The display's dropped fragment and its
  newest-lines tail are `mm_log_tail`, tested on the host and under
  qemu, and never seen on a machine.
- **A cue sheet with more tracks than fit, on a Macintosh**, and nothing
  can produce one: the limit is 99, which is Red Book's own. The panel's
  "and more" is measured against the panel's width by `tests/unit_text.c`
  and has never been photographed on a machine.

- **An image chosen through the panel on a volume that is not the one
  Standard File opens on.** Both images in a run sit on `MMTest`, so the
  second choice never changes volume.
