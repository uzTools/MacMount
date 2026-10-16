# BENCH.md — the hardware sessions, in order

The plan for running this on real Macintoshes. Sessions are in order; each
leaves the next a machine you can trust.

**Results do not go in this file** — they go in `VERIFIED.md`. Every
"expect" is a **prediction**, read off an emulator or somebody else's
code; a machine that disagrees is the result, not a fault. Where the day contradicts a step, fix the step here.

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
- **Apple CD 300** — SCSI, goes on any of the three old machines.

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
- [x] **Four 800K carry floppies**, everything unpacked, resource forks
      intact — no MacBinary decoder needed anywhere.
- [x] **Test images**, synthetic and real. Two floppies carry a 400K MFS
      image so there is always something to mount.
- [x] **A SCSI terminator and a cable.**
- [x] **Apple's CD-ROM software**, on the share at Utilities/6, plus
      5.1.1, two patched builds and both audio players. Installed on the
      LC475: `Apple CD-ROM` **5.3.3**, translators all **5.1**, `Apple
      Photo Access` 2.1. Driver and translators do not move together.
- [x] **Discs** — in hand and read, 2026-10-02: a PC ISO disc, a **Mac
      disc with no ISO on it at all**, a **mixed-mode** disc (track 1
      data, 2–22 audio), a **pure audio** disc, and a **CD-Extra — two
      sessions**, which is the multisession disc. Some are **CD-R and the
      drive reads them**, so discs can now be MADE rather than only
      found. A Photo CD is still the one missing kind.

## Session 0 — the LC475 alone

The CD 300 is attached and Apple's software resident, so **N is this
machine's answer, not a bare machine's**. Config: 7.6.1, 12 MB, `Apple
CD-ROM` 5.3.3, nothing disabled.

- [x] **Install the panel.** `dist/MacMount.bin` off the share, decoded on
      the machine, into the System Folder.
- [x] **Check the icon on the DECODED file** (`MacMount`, not the `.bin` —
      the wrapper is `BINA`/`SITx` and draws generic). Expect a **3.5-inch
      diskette**. Generic on the decoded file → rebuild the desktop,
      Command-Option at startup. *Ran: it draws.*
- [x] **Load an image while it is still on the share.** Expect "That
      volume has no disk driver." (`kMMHostNoDriver`).
- [x] **Copy an image down and mount it.** Expect the volume, padlocked,
      real name and size. *Ran: mounts and unmounts by button and by
      double-click; a write is refused, "the disk is locked".*
- [x] **Run MMLog** — **load first, then MMLog, then mount**: the panel
      opens the driver on load, not on open, and MMLog says "not
      installed" until then. Expect `open -32 N`, `loaded`, `mount`,
      `readnow`. Write **N** down. *Ran: **N = 8**, the ceiling.*
- [ ] **The ejectable A/B** (`OPEN_ITEMS.md` §2.38). Install
      `MacMount-eject.bin` — decodes to `MacMount ejectable` — in place of
      the ordinary panel, restart, mount an image. Four questions: does
      **Eject Disk** go live, does the **Trash** still put it away, does
      the warning go, and **is the volume ever left dimmed and offline**
      (decision 18 — the one that decides it). Then MMLog: expect `eject`,
      `diskout`, and an `unmount` once the volume has gone. Put the
      ordinary panel back afterwards.

Record: N **and what was installed when it was measured**. Drag-and-drop
here proves nothing about the sender — 7.6.1 has a real Drag Manager and
the receiver is in both builds. That is Session 2.

## Session 1 — the LC475 with the CD 300

Done, 2026-10-01 to 2026-10-03. What it leaves this file is how Apple's
CD-ROM software behaves on a real machine, which Session 2 stands on.

- [x] **Apple's driver declines to install with the drive powered off
      at startup.** *Ran 2026-10-02 — and the drive must be off **at
      startup**.* `.AppleCD` is absent from the unit table and opening it
      by name is refused with `fnfErr` (−43).
- [x] **Gives the heap without Apple's DRIVER**, against a drive-on boot:
      zone 4200752 with it, **3981248 without — about 219 KB**. An
      estimate, not a measurement: two runs in the same configuration
      differ by 62 KB on their own, so repeat it if the number is ever
      load-bearing. It does **not** give the heap without Apple's CD
      software — the translators are extensions and load regardless.
- [x] **SWITCHING THE DRIVE OFF IS NOT THIS TEST.** Done without a
      restart, the driver that installed at the previous boot stays
      resident — in the unit table, opening fine — and only loses its
      drive queue entry. It is a real result about a disappearing
      mechanism and it is not this step; a session that conflates them
      concludes the opposite of the truth, which is what happened here
      first.
- [x] **RESTART WITH THE DRIVE ON BEFORE ANYTHING THAT NEEDS IT.** Apple's
      driver binds to the mechanism **once, at startup**, in both
      directions: switching the drive on after a drive-off boot installs
      nothing, and a disc then spins for ever without mounting — a failure
      that looks exactly like broken hardware. *Measured 2026-10-02; the
      front eject button working is the signature of a mechanism no driver
      owns.*
- [x] **Try reading a CD-R.** *It reads them* (2026-10-02). So the disc
      list is **not** fixed: a multisession or Photo CD disc can be
      written on a modern machine and carried here.
- [ ] **Heap growth.** ~140288 bytes at startup, reserved by **Foreign
      File Access alone** — the other three carry no `sysz`. Take it, but
      **the reading that settles it is Session 2's** — System 7 grows its
      heap on demand.

## Session 2 — the Plus at 1 MB, with the drive

The primary target: the 140288 bytes Foreign File Access reserves are
thirteen per cent of this machine.

**READ THIS FIRST: DO NOT HOST THE IMAGE ON A FLOPPY IF THERE IS ONE
DRIVE.** A mount reads the image file through the host disk's driver at
absolute block addresses, so the disk holding the image has to stay in
the drive for as long as the volume is up. On a one-drive Plus you must
swap disks to reach the System, and before 0.7.0 every read after the
swap went to whatever disk was in the drive — listing correctly and
reading somebody else's blocks. 0.7.0 answers `offLinErr` instead and the
Finder unmounts; that makes it safe, not usable. The first bench attempt
spent an evening on symptoms of this: "needs minor repairs", then
"damaged", then an application dying on data it had no reason to
distrust.

*So the image wants to be somewhere that stays put:* a SCSI hard disk,
or a second floppy drive on the back port. Everything on one 800K floppy
does not fit — a System Folder plus the 77 KB panel plus a 400 KB image
is over the disk.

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

**THE FLOPPY TO CARRY IS ONE DISK WITH EVERYTHING ON IT.** Measured:
System, panel and image on separate floppies is **six swaps** to load and
mount; all three on ONE floppy is **zero** (`VERIFIED.md`). A stripped
6.0.8 System Folder — System, Finder, the panel, and nothing else —
leaves about 200 KB on an 800 KB disk, so the image has to be small: the
400 KB MFS fixture does not fit and a 184 KB one does. Build that disk
before the next session on a one-drive machine; a second drive or a SCSI
disk is what lifts the size limit.

*And a floppy written on the LC475 may not read on the Plus at all*,
which cost the same evening: the Plus initialised a disk, read back a
file it wrote itself, and then could not read one small file the LC475
had written to the same disk — `Duplicate` failed with a disk error.
Unexplained, one disk, not yet a finding. Write the carry floppy, then
read it back **on the Plus** before trusting it.

- [ ] **Write the MacMount floppy to an 800K disk** — the kit's
      MacMount.image, in the 1-Floppies folder on the share.
      Double-density, formatted 800K, because the Plus cannot read a
      1.4 MB disk. It already holds both panels, MMLog, MMProbe and a
      400K MFS image, so there is nothing to add. **Read it back on the
      LC475 before you carry it.** *Not `dist/MacMount.dsk` — that is
      the release floppy and carries the two panels alone.*
- [ ] Boot System 6.0.8. Install the panel off that floppy — **take
      `MacMount with dragging`**, not the plain `MacMount`. The next step
      is the sender and it is not in the plain one.
- [ ] **Mount an image, open its window, run MMLog.** Write down
      `open -32 N` — the primary target.
- [ ] **Drag an image file onto the panel's window.** No Drag Manager
      here, so this is the sender: two trap patches and a read of the
      Finder's heap at offsets measured under emulation. Try two files in
      one drag.
      **This decides whether the second panel exists.** Then install the
      plain `MacMount` and drag onto it: **it should do nothing at all.**
      A sender that is unnecessary and one that is silently not running
      look identical otherwise.
- [ ] **Install Apple's CD-ROM software** — 5.1.1 from the kit. This
      machine has never had any. Heap figure before and after, which
      Session 1 could not take.
- [ ] **A SCSI hard disk, if you have one.** The only way to get a
      completion from a real interrupt on a 68000 — all three emulators
      finish every read inside the call.

## Session 3 — the SE/30, only if something disagreed

Not a tier of its own: a 68030 cannot speak for the Plus on alignment, and
it runs the same Systems as the LC475. Use it to repeat surprises, and for
images too big for an 800K floppy.

## Session 4 — the iMac G3, no drive

- [ ] **Install the panel off the share** — no floppy drive here.
- [ ] **Mount an image off the internal disk**, almost certainly HFS+.
      That is the Mac OS 9 route: no readable FCBs, so the extents come out
      of the volume's catalog, found by file number.
- [ ] **Mount an ISO** and let Apple's own ISO 9660 support claim it.
- [ ] **Unmount by Trash, and again by Put Away.**
- [ ] **MMLog, the `readnow` lines** — a real ATA driver may defer where
      emulators complete inline.

## What this hardware cannot reach

- **512 KB under System 4.1** — the emulated floor. Your Plus at 1 MB is
  the primary target instead.

## Where the results go

- panel, driver, mount, drag, mount slot count, heap figures → this
  repository's `VERIFIED.md`

Nothing may be marked run that was not run, and a claim names the machine.
