# BENCH.md — the hardware sessions, in order

Run in order. Results go in `VERIFIED.md`. Every "expect" is a
prediction; if the machine disagrees, that is the result. Session numbers
are permanent. Photograph the screen — a Plus has no screenshot.

## The machines

- **Plus, 1 MB** — the only 68000. 800K floppies only.
- **SE/30, 4 MB** — 68030, SCSI, SuperDrive. Repeats surprises.
- **LC475, 7.6.1** — writes the floppies.
- **iMac G3, OS 9** — PowerPC, HFS+. No floppy.

## The kit

NAS share, folder **MacMountBench**. From the LC475: Chooser ▸ **Server
IP Address…**; needs **DHX UAM** (`Network/DHX UAM/` on the share) in an
`AppleShare Folder` you create in Extensions, then close and reopen the
Chooser. Power-cycle the Wi-Fi bridge when the cable moves machines.

## Before you start

- [x] **MMLog**, **MMProbe**, test images, the four Plus floppies.
- [x] **A SCSI terminator and a cable**.
- [x] **Apple CD-ROM 5.1.1** in `4-Apple` (Foreign File Access, System 6).

## The copy-back — how a session proves the bytes, not just the mount

1. Mount the image from the Macintosh's own disk.
2. On the share, make `5-Reports/<machine> <date>/CopyBack/<image file
   name>/` — named for the FILE that was loaded, cue sheet and all.
3. Drag the mounted volume's icon into that folder. Over about 10 MB:
   open it and drag the largest file, one in a nested folder, and one
   with its own icon.
4. Note it in the session's report; the comparison is run here:

```sh
tools/bench/copyback.py "<share>/3-TestImages/Real/X.cue" "<share>/5-Reports/…/CopyBack/X.cue"
```

PASS: every file matches, both forks. A file the Finder will not copy is
a result — photograph the alert.

## Session 7b — today's panel, on `MacMount.bin`

`OPEN_ITEMS.md` §2.45. **Delete every decoded MacMount panel first.**
`MacMount.bin` is **146176** bytes, dated 12 December **02:03**, built
from a9c3891 (any earlier one is stale). Load seven images or more, a CD among
them.

- [ ] **No flicker.** Scroll with the arrows, the scroll bar and its
      arrows, Unload a row, drop a file: "Load Image…" stays still, and
      each row's icon appears with its name, not after it.
- [ ] **The row icons**, 24 pixels: Apple's floppy, CD and hard disk in
      colour; on a black-and-white screen, our own CD with a grey
      quarter.
- [ ] **The panel's icon**, a CD with a floppy over its hub, in the
      Control Panels folder. If an older one shows, rebuild the desktop
      (Command-Option at startup).
- [ ] **The boxes.** Load an image twice: a Note, with the balloon, and
      no Path line. A compressed image: the question with the Caution
      triangle. A refusal (an ISO with no CD-ROM File Access, for one):
      a Stop, with the hand, and no Driver line.
- [ ] **The progress box**: `AUX ReadMe SE.dart`, **Expand…**: the name in curly quotes, a
      percentage, the bar dark grey on lavender, Cancel on the bar's
      line. Photograph it mid-way.
- [ ] **A folder from the share** (bc19f7b): drag the folder Real in
      3-TestImages, itself, onto the panel. Expect at once "“Real” was
      not loaded. That volume has no disk driver." and nothing loaded.

## Session 8 — the Trash, Eject and the panel, on the everyday MacMount

`DECISIONS.md` 16 and 27. The third ejectable build is merged: the
everyday `MacMount.bin` in `2-Programs` (dated 12 December) is the only
panel, and there is no separate test build or floppy. Delete any decoded
"MacMount" or "MacMount eject3" from an earlier visit first, then
restart. The LC475 (7.6.1) and the SE/30 (6.0.8) have already run the
Trash and Eject (`VERIFIED.md`); what is left is the Plus and the panel
fixes.

Plus, 6.0.8: **the four Plus floppies carry the panel from before the
merge until they are rebuilt** (they still announce `diskInPlace` 8), so
write the first one after the rebuild, or put the everyday `MacMount.bin`
on a disk by hand.

- [ ] Mount `NDIF 800K` and drag "Test Volume" to the **Trash**: expect it
      gone with no alert, and its row saying Mount.
- [ ] Mount it again, select it, **Command-E**: expect the icon to stay
      and its window to read.
- [ ] The panel's **Unmount**: expect the volume gone and no alert.
- [ ] **MMLog**: photograph it, and write down `open -32 N` (expect 8
      at 1 MB); expect `eject` then `unmount` after the Trash.

SE/30, 6.0.8, Finder alone, booted from its hard disk, with the everyday
`MacMount.bin` decoded and installed:

- [ ] Mount an image, then the panel's **Unmount** at once: expect the
      volume gone, no alert, its row saying Mount (it said "A file on
      the volume is still open" before b2adf68).
- [ ] **An image on a floppy**: copy `NDIF 800K` to a floppy, Load it,
      close the panel, select the floppy, **Command-E**, open the panel:
      expect no "Please insert the disk", the row saying "(the floppy's
      name) is not in a drive.", Mount grey; **Unload** works. Again
      with the image mounted before the Command-E: the same row, and
      **Unmount** works.

SE/30, the same panel, for the changes of 12 December (a9c3891):

- [ ] **Locked only while mounted.** Load an image that is not locked:
      the Locked box clear. Mount it: ticked, and Get Info on the file
      in the Finder says Locked.
- [ ] **Unlocked after Unmount.** The panel's Unmount: the box clear,
      Get Info unticked. Mount again, drag the volume to the **Trash**,
      close and open the panel: clear again.
- [ ] **A lock of yours stays.** Lock an image in Get Info, Load,
      Mount, Unmount: still locked.
- [ ] **The walk's box.** Drag the hard disk's icon onto the panel:
      within a second a box naming the folder and file being looked at,
      "Disk images found: N" and Cancel. Click **Cancel**: "Stopped after
      looking at N files: M disk images loaded.", the rows loaded so far
      kept. Again with **Command-period**.
- [ ] **No image in it.** Drag a folder holding no disk image onto the
      panel: "“(folder)” was not loaded. It holds no disk image the panel
      can load."

## Session 2 — the Plus at 1 MB

**READ THIS FIRST: THE IMAGE MUST STAY IN THE DRIVE while its volume is
up** — so it goes on the boot disk (or a second drive, or SCSI). Swap it
out and reads fail with `offLinErr`. Each floppy in `1-Plus Floppies`
boots and carries its own images: boot the one the step needs and
**never swap** (a swap asks for the system disk — the Mac, not MacMount).

Images on these floppies are primed. An image from `3-TestImages` will be
put away with "Please unlock the disk … the desktop file couldn't be
created" — the Finder, not a fault.

**Read each floppy back on the Plus before trusting it** — one written on
the LC475 once did not read on the Plus.

- [ ] **Write the four floppies** on the LC475, from the `.image` files in
      `1-Plus Floppies`, with Disk Copy: double-density media formatted
      800K (the Plus cannot read 1.4 MB).
- [ ] **Floppy 1, the first mount on metal.** Boot it. Control Panel ▸
      MacMount ▸ Load Image… ▸ `NDIF 800K` ▸ Mount: expect "Test Volume"
      on the desktop, padlocked, its window opening with **Read Me** in
      it — open that with TeachText, on the floppy. Then run **MMLog**
      and write down `open -32 N`.
- [ ] **Floppy 1, the rest**, one at a time: `SMI 800K` (mounted, not
      run), `NDIF seg 1of3` (expect "3 segments" on its row and the same
      volume), `UDIF 800K.dmg`. Unmount each before the next: same
      volume name.
- [ ] **Floppy 1, the drag sender.** Leave the panel open, click the
      desktop to bring the Finder forward, open the floppy's window, drag
      `NDIF 800K` and `SMI 800K` together onto the panel's window. Expect
      two rows.
- [ ] **Floppy 2, MFS and the compressed box.** `MFS 56K.img` mounts
      ("MFS Disk"). Then `NDIF ADC`, `DART rle.dart` and `UDIF udzo.dmg`:
      each puts up the box at load: at 1 MB with the Finder alone, not
      enough system memory to mount it compressed, "use MultiFinder or
      expand it" (the floppy has no MultiFinder). Photograph it, then
      Cancel (the floppy has 51K free). `NDIF other codec` is
      refused by method.
- [ ] **Floppy 4, an ISO with no translator.** Foreign File Access and
      High Sierra File Access installed, ISO 9660 File Access not. Load
      `ISO 9660.iso`: expect error -57 and "No File Access extension for
      CD-ROM is installed." Photograph it. Then `High Sierra.iso`: expect
      "MACMOUNT TEST" as a CD. MMLog: `open -32 N` again.
- [ ] **Floppy 3, ISO 9660 and Nero.** `ISO 9660.iso` and `NRG tao.nrg`
      each mount.
- [ ] **A SCSI hard disk, if you have one.** Copy everything in
      `3-TestImages` to it and mount (real interrupt completion).

## Session 3 — the SE/30, only if something disagreed

Repeat surprises, and images too big for an 800K floppy.

## Session 4 — the iMac G3, no drive

Panel 0.8.1, installed off the share. Copy images to the internal disk;
Get Info must say **Mac OS Extended**. **(C)** is a copy-back.

- [ ] **Mount an image off the internal disk.** `HFS 800K.img`, (C).
      Then MMLog: `open -32 N`.
- [ ] **These containers**, (C) on each: BCS Utilities 3, DiskCopy 6.2,
      Jurassic Park, BIGDISK.CUE, Fortune Cookie (photograph the names —
      Joliet ones may show), Firmware Restore (expect the ISO). Nothing
      to install.
- [ ] **A big image, last**: `iMac Cards.cue` and its 126 MB `.bin`,
      copied onto a used disk. (C).
- [ ] **Compressed on PowerPC**: `AppleShare 3.8.smi.bin` with Load
      Compressed and Mount, and `Studio8 Program.dart` with Expand…, (C).
- [ ] **The icons.** A disc image and an HFS image mounted side by side:
      expect Mac OS 9's own CD and hard-disk icons in colour, and a
      floppy image drawing a floppy. Photograph.
- [ ] **Dragging**: three images at once, and a folder of them.
- [ ] **Unmount by Trash, and again by Put Away.**
- [ ] **MMLog, the `readnow` lines** — a real ATA driver may defer.

## Session 9 — AFPProbe: can a program read through AppleShare itself (OPEN_ITEMS 2.37)

A probe, not MacMount. It asks whether, on System 6, a program can find
AppleShare's session and the server's fork reference and read a file with
AFP reads through `.XPP`, as it could on Mac OS 8.1 (emulated). Run it on
the **SE/30 (6.0.8, no MultiFinder)** and on the **Plus**.

1. **LC:** System 7 File Sharing on, one shared folder holding any image
   (an 800K one is enough). Both machines reach it over PhoneNet.
2. **SE/30 or Plus:** AppleTalk active (Chooser). Chooser, AppleShare,
   the LC, log in, mount the shared volume.
3. Run `AFPProbe`. In the dialog pick the image on the shared volume. An
   alert gives a one-line verdict; the machine writes `AFPProbe Report`
   (TEXT, SimpleText or TeachText opens it) on the **boot volume**.
4. Send back `AFPProbe Report`, from each machine, and say which.

**SE/30:** AFPProbe.bin in 2-Programs; decode it on a disk that has the
Chooser and the AppleShare extension (6.0.8's own System Folder does, if
`AppleShare` is in it); the SE/30's System also needs DRVR 40 (`.XPP`), DRVR 41
(`.AFPTranslator`) and ALRT/DITL/STR# -15072, copied from Utilities 1's System, or the
Chooser says "Some AppleShare resources were not installed". **Plus:** boot "AFPProbe Plus
6.0.8.image" in 1-Plus Floppies (written to a floppy on the LC475): it is a complete System
6.0.8 with Chooser, `AppleShare` and AFPProbe, and the report lands on
that floppy; copy it off with TeachText's Save As to a shared volume or
read it on the Plus. If the run stalls, the report holds everything up to
the stall (it is written after every step); an AFP call that does not
finish in 10 s ends the run.

## Session 10 — MacMount mounts an image off an AppleShare volume (branch `afp-read`, decision 53)

Experimental, AppleTalk only. **Left to run: the SE/30 (6.0.8)**, to the LC
over PhoneNet. (The Plus ran on 2026-12-13: `VERIFIED.md` § `An image
mounted off an AppleShare volume, on a real Plus under System 6.0.8
(2026-12-13)`.)

1. **LC:** File Sharing on; share one folder holding an 800K image.
2. **SE/30:** decode `MacMount AFP test.bin` (2-Programs) on a disk with
   the Chooser and the AppleShare extension, **after deleting any older
   decoded MacMount**; put it in the System Folder (a cdev). The System
   also needs the DRVR 40/41 and ALRT/DITL/STR# -15072 as in Session 9.
   If Mount says "The driver would not open: error -108", the boot
   blocks' system heap is too small: say so, with the machine's RAM.
3. Chooser, AppleShare, the LC, log in, mount the shared volume.
4. Control Panel, MacMount: drag or Load the image from the share. **Say
   what its row says** (it should end "file server, experimental"), then
   Mount.
5. Open a file inside the mounted volume.
6. Press Unmount. Mount again, then drag the volume to the Trash.
7. **Report:** the row's text after each step, any error or alert with
   its number, and whether the SE/30 still answers. Take a
   photograph of the row after step 4. MMLog, if it is on the disk.

## What this hardware cannot reach

- **512 KB under System 4.1** — the floor is emulated only.

## Where the results go

Everything → `VERIFIED.md`; copy-backs → `5-Reports`, checked with
`tools/bench/copyback.py`. A claim names the machine.
