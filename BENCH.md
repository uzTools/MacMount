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

- [x] **MMLog**, **MMProbe**, test images, the Plus floppies.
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

## Session 13 — 0.9.3, the release candidate

**`MacMount.bin` in `2-Programs` is 165632 bytes, built 30 December at 09:40**, 0.9.3
before its tag; Get Info on the decoded panel says **0.9.3**. On every
machine, **delete every decoded MacMount first** ("MacMount", "MacMount
with dragging", "MacMount AFP test"), install this one, restart. The five
Plus floppies in `1-Plus Floppies` carry the same panel; rewrite them on
the LC475. Sessions 15, 16 and 17 use this same build: do 16 first, it
is the restart.

**LC475, 7.6.1**

- [ ] **Compressed, mounted.** Load `AUX ReadMe SE.dart`, choose to
      mount it compressed, Mount: its window opens and a file reads.
- [ ] **Dragging**: three images at once from a Finder window, then a
      folder of them: one row each.
- [ ] **Eight at once**: mount eight; the ninth's Mount is grey with
      its reason.

- [ ] **Desktop icons** (decision 54). A real floppy in the drive, and
      mounted beside it: a floppy image (`NDIF 800K`), an ISO 9660 CD
      image and a hard-disk-sized HFS image. Photograph the four icons
      together: each image should show its medium with a page in the
      corner, in black and white on 7.6.1, the ISO 9660 one no longer a
      blank document; Get Info on each says "MacMount image".

- [ ] **A PC disk and an Apple II disk** (decision 55): `PC 720K.img` and
      `ProDOS 800K.image` in `3-TestImages`, then an image of a
      floppy a PC really wrote, if there is one. Mount, open a file,
      Unmount. PC Exchange has to be on.

**SE/30, 6.0.8, Finder alone, from its hard disk**

- [ ] **Unmount at once.** Mount an image, then the panel's Unmount
      straight away: the volume gone, no alert, the row says Mount.
- [ ] **The file left alone.** Mount an image that is not locked: Get Info
      does not say Locked. Unmount: not locked, its Modified date as
      before.
- [ ] **A lock of yours stays, and is said.** Lock an image in Get Info,
      Load: "Locked in Get Info: it can only be read." at the foot of the
      panel. Mount, Unmount: still locked.
- [ ] **The walk's box.** Drag the hard disk's icon onto the panel:
      within a second a box naming what is being looked at, "Disk images
      found: N", Cancel. Click **Cancel**: "Stopped after looking at N
      files: M disk images loaded.", rows so far kept. Again with
      **Command-period**.
- [ ] **No image in it.** Drag a folder holding no disk image onto the
      panel: "“(folder)” was not loaded. It holds no disk image the panel
      can load."
- [ ] **An image on a floppy**: copy `NDIF 800K` to a floppy, Load it,
      close the panel, eject the floppy with **Command-E**, reopen the
      panel: no "Please insert the disk"; the row says "(the floppy's
      name) is not in a drive.", Mount grey; Unload works.
- [ ] **A file server** (experimental): Chooser, AppleShare, the LC, log
      in. Load an image from the share: its row ends "on a file server
      (experimental)". Mount, open a file, Unmount with the button, Mount
      again, drag the volume to the Trash. Then two or three images from
      the share mounted at once.
- [ ] **A lost server** (SE/30, over LocalTalk): mount an image from the
      share, then turn File Sharing off on the LC. At the next click in
      the panel: the box "…its connection to the file server was lost.",
      the volume unmounted, the row "Its file server is not connected.".
      Turn File Sharing on, log in again: the row comes back by itself;
      Mount reads. The same on the Plus's file-server floppy.
- [ ] **A Finder copy out of a server image**: mount an image from the
      share that holds a file of 100 KB or more; drag that file from the
      mounted volume to the internal disk. Expect it to copy (the LC475
      does under 0.9.2); a freeze, clock and pointer stopped, is the
      result to photograph.

**Plus, 1 MB, 6.0.8 — the first local mount on the primary target**

The image must stay in the drive while its volume is up, so each floppy
boots and carries its own images: boot the one the step needs and never
swap. Read each floppy back on the Plus before trusting it.

- [ ] **Floppy 1.** Control Panel ▸ MacMount ▸ Load Image… ▸
      `NDIF 800K` ▸ Mount: "Test Volume" on the desktop, padlocked, its
      window holding **Read Me**; open it in TeachText. Then `SMI 800K`,
      `NDIF seg 1of3` ("3 segments" on its row), `UDIF 800K.dmg`, one at
      a time. Then drag `NDIF 800K` and `SMI 800K` together from the
      floppy's window onto the panel: two rows. **MMLog**: write down
      `open -32 N` (expect 8).
- [ ] **Floppy 1, the Trash and Eject.** Mount `NDIF 800K`, drag "Test
      Volume" to the Trash: gone, no alert, row says Mount. Mount again,
      select it, **Command-E**: the icon stays and its window reads.
- [ ] **Floppy 2.** `MFS 56K.img` mounts ("MFS Disk"). `NDIF ADC`: the
      box at load says there is not enough system memory to mount it
      compressed; photograph, Cancel. `NDIF other codec`: refused by
      method.
- [ ] **Floppy 3.** `ISO 9660.iso` and `NRG tao.nrg` each mount as a CD.
- [ ] **Floppy 4.** `ISO 9660.iso`: "This Macintosh cannot access a CD-ROM
      (error -57). Please install a CD-ROM driver." `High Sierra.iso`: "MACMOUNT TEST" as a
      CD.
- [ ] **The file-server floppy**, `MacMount AFP Plus 6.0.8`: Chooser,
      AppleShare, the LC, log in; then the same steps as the SE/30's file
      server, the Finder copy included.

## Session 15 — the image file kept open (decision 56)

The panel CLOSED for every step after the mount.

- [ ] **Plus, 6.0.8**: mount an image, close the panel, drag the image to
      the Trash; expect the Finder to refuse. Drag the volume to the
      Trash, then the image: it goes.
- [ ] **LC475, 7.6.1**: the same; then a long Finder copy out of one
      image while another's volume goes to the Trash; expect the copy to
      end and compare (copy-back).
- [ ] **iMac G3, OS 9**: the same as the Plus, with the image on the hard
      disk.

## Session 16 — the driver opened at startup (decision 57)

**Keep a startup disk without it**: a fault here stops
the machine starting up. Install, restart twice.

- [ ] **Plus, 6.0.8** and **SE/30, 6.0.8 with AppleShare**: starts up; open
      MMLog before the panel: it shows `open -32 8`. Then load and mount.
- [ ] **LC475, 7.6.1** and **iMac G3, OS 9**: the same.
- [ ] **Plus or SE/30, MountImage installed too**: both mount.

## Session 17 — writing to an image (decision 59)

Work on a **copy** of each image. For each: load, untick
Read-only, Mount, copy a file of 200K or more in, make a folder, unmount;
the box must be ticked again. Then copy the image back to the share for the
host's check (`tools/vmac/hfscheck.py`).

- [ ] **Plus, 6.0.8**: a raw 800K image and a Disk Copy 4.2 one, on a floppy
      or the hard disk. Expect the folder and the file there at the next
      mount.
- [ ] **The Disk Copy 4.2 one again, and Shut Down with it mounted**; then
      open it in Disk Copy 4.2 or 6: no checksum complaint.
- [ ] **LC475, 7.6.1**: the same two, and a long Finder copy in while MMLog
      is open.
- [ ] **iMac G3, OS 9**: a raw image on the HFS+ disk, both ways of ending.
- [ ] **LC475**: a "Read/Write" image made in Disk Copy 6, written to, then
      opened in Disk Copy again; and a PC floppy image, where PC Exchange is.
- [ ] **Lock an image in Get Info**: the box is grey and the panel says so.

## Session 4 — the iMac G3, no drive

Panel 0.9.0, installed off the share. Copy images to the internal disk;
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
