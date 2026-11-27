# BENCH.md — the hardware sessions, in order

The plan for running this on real Macintoshes. Sessions are in order; each
leaves the next a machine you can trust.

**Results do not go in this file** — they go in `VERIFIED.md`. Every
"expect" is a **prediction**, read off an emulator or somebody else's
code; a machine that disagrees is the result, not a fault. Where the day contradicts a step, fix the step here.

**Every step here tests MacMount.** Measuring Apple's CD-ROM software,
a SCSI mechanism or another program's extension is not this file's
business. Session numbers are identifiers — `VERIFIED.md` cites them —
so a session that is removed leaves a gap rather than a renumbering.

Photograph the screen — there is no screenshot on a Plus, and a bomb box
is a photograph.

## The machines

- **Plus, 1 MB** — the only 68000. Every claim about alignment and about
  the floor comes from here. 800K floppies, not 1.4 MB.
- **SE/30, 4 MB** — 68030, SCSI, SuperDrive. The repeat machine.
- **LC475, 7.6.1** — writes the floppies; the only 8.1-capable machine
  with a floppy drive.
- **iMac G3, OS 9** — real PowerPC, real HFS+, a driver that defers. No
  floppy.

## The kit

On the NAS, in **MacMountBench** at the top of the Mac share, with a
READ-FIRST and a NOTES per folder. Read-only as far as this repository is
concerned.

*Reaching the share from the LC475:* the NAS speaks AFP over TCP and no
AppleTalk, so only **Server IP Address…** finds it, and it needs Apple's
**DHX UAM** (`Network/DHX UAM/` on the share) dropped into an
`AppleShare Folder` you create in Extensions — 7.6.1's installer places
neither. No restart; close and reopen the Chooser. The Wi-Fi bridge learns
one wired MAC, so power-cycle it when the cable moves machines.

## Before you start

- [x] **MMLog**, and **MMProbe**.
- [x] **The Plus floppies**, four bootable ones, everything unpacked,
      each carrying the images its step mounts (Session 2).
- [x] **Test images**, synthetic and real.
- [x] **A SCSI terminator and a cable**, for a SCSI hard disk.
- [x] **Apple CD-ROM 5.1.1**, in the kit's `4-Apple`, for Foreign File
      Access and its modules — the ISO step on System 6, which has none.

## The copy-back — how a session proves the bytes, not just the mount

"It mounts" says the master directory block came out right and nothing
past it. Whether a read across a seam, past a CD sector's header,
through a zero-filled chunk or out of an expansion returns the right
bytes is what a copy-back answers, and it is a test that can go red.

1. Mount the image from the Macintosh's own disk.
2. On the share, make `5-Reports/<machine> <date>/CopyBack/<image file
   name>/` — named for the FILE that was loaded, cue sheet and all.
3. Drag the mounted volume's icon into that folder. A volume over about
   10 MB: open it and drag a handful instead — the largest file, one in
   a nested folder, and one with an icon of its own.
4. Note it in the session's report; the comparison is run here:

```sh
tools/bench/copyback.py "<share>/3-TestImages/Real/X.cue" "<share>/5-Reports/…/CopyBack/X.cue"
```

**PASS** is every copied file matching byte for byte, data fork and
resource fork, against the same file read out of the image by code that
shares nothing with MacMount's. **FAIL** names the file, the fork and the
first byte that differs. A file the Finder will not copy is a result —
photograph the alert.


## Session 7b — the fix list, on `MacMount-fix35.bin`

`OPEN_ITEMS.md` §2.45, each line closed by what you see here — and fix35
is fix25 with the decoders rewritten (M144 to M153), so four more lines at
the end. Delete any decoded fix24 or fix26 to fix34 first: fix35 is
**123136** bytes as a `.bin`, fix34 117248. Load **seven or more**
images so the list scrolls.

- [ ] **Keys.** Up and Down move the selection; a letter selects the
      first row starting with it; Return mounts or unmounts the selected
      row.
- [ ] **Scroll away.** Scroll the list so the selected row is out of
      sight and leave it ten seconds: the list must stay where you put
      it. Then type that row's letter: the list comes back to it.
- [ ] **Shaded.** Every mounted row's icon is drawn grey (checkered), and
      only those.
- [ ] **Grey Mount says why.** Fill the slots (eight here), select an
      unmounted row: Mount grey, and the line under the list says
      "All mount slots in use: unmount one first."
- [ ] **Path line.** Load `AppleShare 3.8.smi.bin` with **Load
      Compressed** and Mount it, then load the same file again: one box,
      "already loaded", ending **async** — and no second row.
- [ ] **Audio disc.** `Audio only.cue`: a disc on its row and on the
      desktop, not a floppy.
- [ ] **Speed.** Scroll the full list up and down: are the icons drawn
      with the rows, or after them?
- [ ] **Expanding, timed.** `AppleShare 3.8.smi.bin`, Mount, save it as
      a file as before: from Save to the volume on the desktop, with a
      watch. `fix2` took **65 s** here; on an emulated Plus the decoding
      alone is now 3.9× faster than it was then, a little ahead of Apple's
      own. Then
      copy a file off it, as the copy-back does, to see the bytes are
      right.
- [ ] **Compressed, timed.** Unload AppleShare first. Load it again:
      the box asks — **Load Compressed**, then Mount, and time from Mount
      to its window with a watch (13.9 s on an emulated Plus; Apple's own
      took 23 s here). Open its Read Me, then drag the volume onto a disk
      and time the copy.
- [ ] **LZH, timed.** `AUX ReadMe SE.dart`: the box offers Load
      Compressed now — take **Expand…**, then Mount, the same way: from
      Save to **Read Me** on the desktop, with a watch. On an emulated
      Plus its decoding takes 88 s, 3.7 min before fix30, and Apple's
      own DART takes 6.4 min; the LC should be several times faster.
- [ ] **LZH compressed, timed.** Unload the expanded one and its
      archive. Load `AUX ReadMe SE.dart` again, **Load Compressed**,
      Mount: from Mount to the **Read Me** window, with a watch (12.2 s
      on an emulated Plus), then open its Read Me (about 18 s there,
      TeachText launched off the volume). Then `AUX Boot Quadra.dart`,
      1.4 MB, the same: its window shows the installer's own icon.

## Session 2 — the Plus at 1 MB

The primary target, and the only 68000: the first mount on metal, the
mount-slot count at the memory the program is designed for, and the drag
sender, which exists for this System alone.

**READ THIS FIRST: ON ONE DRIVE, THE IMAGE GOES ON THE DISK YOU BOOTED
FROM.** A mount reads the image file through the host disk's driver at
absolute block addresses, so the disk holding the image has to stay in
the drive for as long as the volume is up. On a one-drive Plus you must
swap disks to reach the System, and before 0.7.0 every read after the
swap went to whatever disk was in the drive — listing correctly and
reading somebody else's blocks. 0.7.0 answers `offLinErr` instead and the
Finder unmounts; that makes it safe, not usable. The first bench attempt
spent an evening on symptoms of this: "needs minor repairs", then
"damaged", then an application dying on data it had no reason to
distrust.

*So the image wants to be somewhere that stays put:* the boot floppy
itself, a second floppy drive on the back port, or a SCSI hard disk.
On the boot floppy it has to be small — a stripped System Folder and the
123K panel leave about 130K — which is what the floppies below are built
around.

**AND WITH ONE DRIVE EVERY SWAP IS A FIGHT — AND IT IS NOT THIS
PROGRAM.** Measured in emulation against Apple's own System Tools 6.0.8
floppy (`VERIFIED.md`, `tools/vmac/swapcount.py`) three ways: Standard
File's Eject, the Finder's File ▸ Eject with the panel open, and **with
nothing of ours open at all**. All three are identical — the boot floppy
comes out, System 6 puts up **"Please insert the disk: System Tools"**,
and the other floppy is refused. The third run is the one that matters:
MacMount is not involved in any of it.

**THE STALL IS CONFIRMED ON HARDWARE.** The bench ran Control Panel ▸
Load Image ▸ Eject on the Plus and the machine asked for the system disk
immediately, exactly as in emulation. So that route is dead on the real
machine too, and the demand for the boot volume is a Macintosh behaviour
rather than an emulator artefact.

*But do not read the refusal as the machine's.* Mini vMac gives every
image a drive of its own and cannot model one drive with disks going in
and out, so what those runs measure is the emulator. **Swapping works on
the bench** — this was reported from the hardware, and it is why the
sentence that used to be here, about a one-drive Mac, is gone.

*It is not impossible — the bench got through it* — but every attempt
costs repeated swapping, which is what "a lot of back and forth" was.

**SO EVERY FLOPPY HERE BOOTS AND CARRIES ITS OWN IMAGES.** Measured:
System, panel and image on separate floppies is **six swaps** to load and
mount; all three on ONE floppy is **zero** (`VERIFIED.md`). The kit's
`1-Plus Floppies` holds four, each Apple's System Tools 6.0.8 floppy
with the Installer, Monitors and Startup Device taken off and the panel
in its System Folder, and 15 to 50K left free for the Finder. Boot the
one whose images the step needs; nothing is ever swapped. A second drive
is not needed, and does no harm.

*The images on them are PRIMED*: a System 6 Finder has written a Desktop
file onto each volume. One with none is put away again, read-only, with
"Please unlock the disk … the desktop file couldn't be created", which
is the Finder and not MacMount (`MACOS-NOTES.md`) — and every synthetic
image in `3-TestImages` has none. So **an image off the share will do
that here**; the ones on these floppies will not. The NDIF, UDIF, SMI
and DART images on them are all one 800K HFS volume, the size of a
floppy, packed into a few kilobytes because the free space is in no file.

*And a floppy written on the LC475 may not read on the Plus at all*,
which cost an evening once: the Plus read back a file it wrote itself
and then could not read one the LC475 had written to the same disk.
Unexplained, one disk. Read each floppy back **on the Plus** before
trusting it.

- [ ] **Write the four floppies** on the LC475, from the `.image` files in
      `1-Plus Floppies`, with Disk Copy: double-density media formatted
      800K, because the Plus cannot read a 1.4 MB disk. Each one booted
      alone in Mini vMac, a Plus at 1 MB, and mounted off itself.
- [ ] **Floppy 1, the first mount on metal.** Boot it. Control Panel ▸
      MacMount ▸ Load Image… ▸ `NDIF 800K` ▸ Mount: expect "Test Volume"
      on the desktop, padlocked, and its window to open with **Read Me**
      in it — open that with TeachText, which is on the floppy. Then run
      **MMLog** and write down `open -32 N`: the primary target's number.
- [ ] **Floppy 1, the rest of it**, one at a time: `SMI 800K` (an
      application, mounted rather than run), `NDIF seg 1of3` (expect "3
      segments" on its row and the same volume), `UDIF 800K.dmg`.
      Unmount each before the next: they are one volume and the Finder
      will not show two of the same name.
- [ ] **Floppy 1, the drag sender.** Leave the panel open, click the
      desktop to bring the Finder forward, open the floppy's window, and
      drag `NDIF 800K` and
      `SMI 800K` together onto the panel's window. No Drag Manager here,
      so this is the sender: two trap patches and a read of the Finder's
      heap at offsets measured under emulation. Expect two rows.
- [ ] **Floppy 2, MFS and the compressed box.** `MFS 56K.img` mounts
      ("MFS Disk"), which the Plus reads out of ROM. Then `NDIF ADC`,
      `DART rle.dart` and `UDIF udzo.dmg`: each puts up the box at load.
      At 1 MB under emulation it said there is not enough memory to mount
      it compressed and offered Expand… only — photograph what it offers
      on this machine, and Cancel: the expansion is 800K and the floppy
      has 50K. `NDIF other codec` is refused by method.
- [ ] **Floppy 4, an ISO with no translator for it.** Foreign File
      Access and High Sierra File Access are in its System Folder, ISO
      9660 File Access is not. Load `ISO 9660.iso`: expect error -57 and
      "No File Access extension for CD-ROM is installed." Photograph it.
      Then `High Sierra.iso`: expect it to mount, "MACMOUNT TEST" as a
      CD. MMLog: `open -32 N` again, because Foreign File Access reserves
      about 137K of the same system heap at startup.
- [ ] **Floppy 3, ISO 9660 and Nero.** Foreign File Access and ISO 9660
      File Access. `ISO 9660.iso` and `NRG tao.nrg` each mount.
- [ ] **A SCSI hard disk, if you have one.** The only way to get a
      completion from a real interrupt on a 68000 — all three emulators
      finish every read inside the call — and what lifts the size limit
      on images: everything in `3-TestImages` then, copied to that disk.

## Session 3 — the SE/30, only if something disagreed

Not a tier of its own: a 68030 cannot speak for the Plus on alignment, and
it runs the same Systems as the LC475. Use it to repeat surprises, and for
images too big for an 800K floppy.

## Session 4 — the iMac G3, no drive

**The most valuable machine here after the Plus**: every mount on it
reads extents out of an HFS+ catalog by file number (decisions 37 and
38), and no physical machine has run that path. Panel 0.8.1, installed
off the share. Copy images to the internal disk — check Get Info says
**Mac OS Extended**; if it says Standard, that run does not count for
this. **(C)** is a copy-back.

- [ ] **Mount an image off the internal disk.** `HFS 800K.img`,
      (C). Then MMLog: `open -32 N` on a G3.
- [ ] **These containers**, (C) on each: BCS
      Utilities 3, DiskCopy 6.2, Jurassic Park, BIGDISK.CUE, Fortune
      Cookie (photograph the names — Mac OS 9's translator may show
      Joliet ones), Firmware Restore (expect the ISO). Apple's own ISO
      9660 support claims the discs; nothing to install.
- [ ] **A big image, last**: `iMac Cards.cue` and its 126 MB `.bin`,
      copied onto a disk that has been in use. A file that size on a
      used disk is likely in several pieces, so this is the catalog walk
      with extents to follow. (C).
- [ ] **Compressed on PowerPC**: `AppleShare 3.8.smi.bin` with Load
      Compressed and Mount, and `Studio8 Program.dart` with Expand…, (C).
- [ ] **The icons.** A disc image and an HFS image mounted side by side:
      expect Mac OS 9's own CD and hard-disk icons in colour, and a
      floppy image drawing a floppy. Photograph.
- [ ] **Dragging**: three images at once, and a folder of them.
- [ ] **Unmount by Trash, and again by Put Away.**
- [ ] **MMLog, the `readnow` lines** — a real ATA driver may defer where
      emulators complete inline.

## What this hardware cannot reach

- **512 KB under System 4.1** — the emulated floor. Your Plus at 1 MB is
  the primary target instead.

## Where the results go

- panel, driver, mount, drag, mount slot count, heap figures → this
  repository's `VERIFIED.md`
- copy-backs → `5-Reports` on the share, checked here with
  `tools/bench/copyback.py`, and the verdict into `VERIFIED.md`

Nothing may be marked run that was not run, and a claim names the machine.
