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
`MacMount.bin` is **140928** bytes, dated 10 December **23:26**, built
from bc19f7b (any earlier one is stale). Load seven images or more, a CD among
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

## Session 8 — the eject3 test build, `MacMount-eject3.bin`

`OPEN_ITEMS.md` §2.38. **A test build, not for everyday use**:
`MacMount-eject3.bin`, **141056** bytes, dated 11 December **12:27**,
built from 11abe53 (the shrunk driver), decodes as "MacMount eject3".
Delete any decoded "MacMount eject3" from an earlier visit first. **One panel at a
time** (NOTES.txt in 2-Programs): unmount everything, take MacMount
out, restart, put "MacMount eject3" in its place, restart. Both open
`.MacMount`, and the first one opened after a restart is the driver both
then use. Put MacMount back afterwards. It is the one running if Get
Info on a mounted CD image says "Where: … MacMount image".

LC475, 7.6.1 — `Eject Disk` once hung this machine (mode 1):

- [ ] **Eject Disk first.** Mount a CD image, select its volume, Special
      ▸ Eject Disk. Expect the icon to stay and its window to open and
      read; no "Please insert the disk", no hang. If it hangs: photograph,
      restart, and stop the session here.
- [ ] **The Trash**: expect it gone with no alert, and its row saying
      Mount.
- [ ] **Put Away** (Command-Y): the same.
- [ ] **Get Info**: "Where:" names the volume and "MacMount image".
- [ ] **Mount it again** from its row, then the panel's **Unmount**: the
      row says Mount.
- [ ] **MMLog**: photograph it. Expect `eject 7 0` (or the drive's
      number) after Eject Disk, then reads; after the Trash or Put Away,
      `eject` and `unmount`.

Plus, 6.0.8, the floppy `MacMount Plus 1 eject3.image` (write it on its
own disk; the desktop says "Plus 1 eject3"):

- [ ] Mount `NDIF 800K` and drag "Test Volume" to the **Trash**: expect it
      gone with no alert, and its row saying Mount.
- [ ] Mount it again, select it, **Command-E**: expect the icon to stay
      and its window to read.
- [ ] The panel's **Unmount**: expect what the everyday panel does here.
- [ ] **MMLog**: photograph it, and write down `open -32 N` (expect 8
      at 1 MB); expect `eject` then `unmount` after the Trash.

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

## What this hardware cannot reach

- **512 KB under System 4.1** — the floor is emulated only.

## Where the results go

Everything → `VERIFIED.md`; copy-backs → `5-Reports`, checked with
`tools/bench/copyback.py`. A claim names the machine.
