# BENCH.md — the hardware sessions, in order

**No physical Macintosh has run any of this.** Everything claimed in
`VERIFIED.md`, in this repository and in every sibling, comes off an
emulator. This file is the plan for changing that, ordered so that the
fewest sessions produce the most, and written to be read on a phone at
the machine.

**Results do not go in this file.** They go in the record of the repository
the run is about — MacMount's `VERIFIED.md` for the panel and the driver,
CDdriver's for anything CDProbe reported, MFS File Access's for a floppy,
CD Player's for an audio disc, and CD File Access's **`SPEC.md`**, which
is where that repository keeps what has been run because it has no
`VERIFIED.md`. The list at the foot of this file is the one to trust. This file is imperative and
predictive throughout. Where the day contradicts a step, fix the step
here and put the run in the other file. A runbook that has started
reporting is a runbook nobody can use twice.

**Every "expect" below is a prediction**, read out of somebody else's
code or off an emulator. A machine that disagrees is the result, not a
fault.

## How to use this

Sessions are in order. Do not skip forward: each one leaves the next one
with a machine you can trust.

Each step says what to do, what to expect, and what to write down.
Photograph the screen — there is no screenshot on a Macintosh Plus, and a
bomb box is a photograph. Reports come home on a floppy to the LC475 and
onto the NAS from there.

## The hardware, and what only each machine can say

- **Plus, 1 MB** — the only 68000. Every claim about misaligned access
  and about the floor comes from an emulated Plus and from nothing else.
  Reads 800K floppies and **not** 1.4 MB ones.
- **SE/30, 4 MB** — a 68030 with SCSI and a SuperDrive. The repeat
  machine, and the one with room.
- **LC475, 7.6.1** — the transport hub: it writes the floppies. Also the
  only machine here that can run Mac OS 8.1 *and* has a floppy drive,
  which is one whole session on its own.
- **iMac G3, OS 9** — real PowerPC, a real HFS+ disk, a driver that
  really defers. No floppy, and the SCSI drive cannot reach it.
- **Apple CD 300** — SCSI, goes on any of the three old machines.

## Where the kit is

Everything named below is assembled on the NAS, in **MacMountBench** at
the top of the Mac share, with a READ-FIRST and a NOTES file per folder.
Built programs, the carry floppy images, the test images, Apple's CD-ROM
software in four versions, Mac OS 8.1, and three third-party CD drivers.
Read-only as far as this repository is concerned: nothing in it is
published, and nothing here depends on it.

## What has to exist before you start

- [x] **CDProbe, both binaries.** The ordinary one and the variant with
      the empty-drive skip removed. Built on the Linux side, never at the
      bench. Which one you need is decided in Session 1 and you cannot
      build the other one there. Both are on the CDProbe floppy, and the
      variant announces itself in its own report banner so two reports
      cannot be confused.
- [x] **MMLog**, built the same way (`mac/mm_logapp.c`). It reads the
      driver's log ring back and is the third witness for every mount.
- [x] **Four 800K carry floppies**, each holding what one session needs,
      with every program already unpacked and its resource fork intact —
      so no MacBinary decoder is needed on any machine. Write them with
      Disk Copy on the LC475, on **double-density media formatted 800K**:
      the Plus cannot read a 1.4 MB disk.
- [x] **Test images**, synthetic and real, in the kit. Two of the carry
      floppies hold a 400K MFS image so that whichever disk is in the
      machine there is something to mount — and 400K is what fits, since
      an 800K image does not fit on an 800K floppy beside anything at
      all. A real HFS-in-image mount on the Plus therefore wants a SCSI
      disk, or it happens on the SE/30 off a 1.4 MB disk.
- [ ] **The three siblings' binaries**, built in their own repositories
      and needed here: **CD File Access** (Session 1 Boot C and again on
      the Plus in Session 2), **MFS File Access** (Session 5) and the
      **UzTools Installer** (Session 6) and **CD Player** (Session 1,
      Boot A with the audio disc). None of them is built in this
      repository, and the LC475 is the only machine that writes floppies
      — so a binary missing when Session 0 writes its disks costs a trip
      back rather than a rebuild.
- [ ] **Discs**: a pressed data CD, a pressed Macintosh or hybrid CD, an
      audio CD, and a CD-R if you have one. A multisession or Photo CD
      disc if one exists in the house — it closes three open items at
      once.
- [x] **A SCSI terminator and a cable.** In hand.
- [x] **Apple's CD-ROM software.** Already on the share, unpacked, at
      Utilities/6 — Apple's own Installer and its Tome, which places the
      driver and the four File Access extensions itself. The kit adds
      5.1.1, two patched builds and both audio players. **What is
      installed on the LC475 is `Apple CD-ROM` 5.3.3, and it is not one
      of the three whose code has been read**, so the disk-in-place byte
      and the class table are predictions for it and not measurements.
      Its translators are a version of their own and older than it —
      `Foreign File Access`, `ISO 9660 File Access`, `High Sierra File
      Access` and `Audio CD Access` all 5.1, with `Apple Photo Access`
      2.1 beside them. The driver and the translators do not move
      together, so a session that records one of those numbers has not
      recorded the other.
- [x] **A route from the LC475 to the share**, which is not a given and
      cost a session to find. The NAS speaks AFP over TCP and **no
      AppleTalk at all**, so it never appears in the Chooser's list of
      servers: only **Server IP Address…** reaches it. It offers
      `DHX2` and `DHCAST128` and nothing else, so the machine needs
      Apple's **DHX UAM** — and under 7.6.1 the AppleShare 3.8.3
      installer places neither that file nor the `AppleShare Folder` in
      Extensions it belongs in, because Apple's own Read Me makes both
      conditional on System 8.5. Create the folder, drop the file in,
      close and reopen the Chooser; no restart. The UAM is on the share
      at `Network/DHX UAM/`, in MacBinary, and it is 68K code.
      The Wi-Fi bridge in front of the machine learns one wired MAC, so
      the address is static rather than a lease and the bridge wants a
      power cycle whenever the cable moves to another Macintosh.

## Session 0 — the LC475 on its own

The point of this session is that everything after it can be trusted.

**The CD 300 is already attached and Apple's CD-ROM software is already
resident**, which Session 1 needs anyway and which this session cannot
undo. So **N below is that machine's answer and not a bare machine's** —
Apple's software is system heap, and the capacity is asked for rather
than stated (decision 40). That is why the configuration is written down
beside the number instead of being assumed from the model.

*The configuration, as it stands:* System 7.6.1, 12 MB, `Apple CD-ROM`
5.3.3 with the five translators above, and **nothing disabled**. Expect
**N = 8**, the ceiling and `MM_DRVR_MAX_MOUNTS` — because System 7 grows
the system heap on demand where System 6 fixes it at boot, so the gate
should come down nowhere. A smaller N is the result worth having: it
says Apple's resident software cost more than this machine's heap would
grow back, which is the one thing no emulator tier here has ever been
asked. **Read it off MMLog and not off About This Macintosh** — that
window's largest unused block is the application zone's, and a mount
slot comes out of the system heap.

- [x] **Install the panel first**, because nothing else here runs without
      it. Take `dist/MacMount.bin` off the share, decode it on the
      machine, and put the file in the System Folder. Do not use the
      installer — it is unproven and it is Session 6.
      **It decodes to a file called `MacMount`** — the download names and
      the decoded names agree from 0.6.3 on, and the other download,
      `MacMount-dragging.bin`, decodes to `MacMount with dragging`. That
      pair is how you tell them apart on the machine, and Session 2 is
      where it matters.
      **The icon test is on the DECODED file — the one called
      `MacMount`, not the `.bin`.** The `.bin` is stamped `BINA`/`SITx`
      and draws as a generic document on any machine without StuffIt
      Expander; that says nothing about the panel. Decode first, then
      look. **Expect a 3.5-inch diskette**, a shutter at the top and
      three lines on its label. It is a diskette and not a disc on
      purpose (`mac/mm_cdev.r`), because a floppy image is the on-ramp —
      so "it looks like a floppy" is the icon working, not the Finder
      falling back to a disk icon.
      *Run on the LC475, 7.6.1, 2026-09-28, and it draws* — the first
      physical Macintosh to read the bundle bit off this file, where
      before there were only two emulated Finders (`VERIFIED.md`). If
      the generic icon appears on the DECODED file, the answer is
      probably the Desktop file — rebuild the desktop with Command and
      Option held down at startup, and write down which of the two it
      was.
- [x] **Try loading an image while it is still on the share**, once, and
      before anything is copied down. Expect the panel to refuse it with
      **"That volume has no disk driver."** — the capture reads the host
      volume through its own disk driver and a file server has none
      (`kMMHostNoDriver`). This refusal has never run on any machine
      anywhere. Ten seconds, and it retires it.
- [x] **Copy an image from the NAS to the LC475's own disk.**
- [ ] **Mount the local copy.** Expect the volume on the desktop,
      padlocked, with its real name and size. Open its window.
- [x] **Run MMLog.** Expect `open -32 N`, a `loaded` line, a `mount`
      line, and `readnow` lines. Write **N** down: it is how many mount
      slots this machine granted, and no constant anywhere states it.
      **Run on 2026-09-28: `N = 8`**, the ceiling and `MM_DRVR_MAX_MOUNTS`,
      which is what this session predicted (`VERIFIED.md`).
      **A 7.6.1 Finder asks the driver about a mounted volume's icon over
      and over**, and on a panel built before 2026-09-28 every one of
      those refusals wrote a line: the ring came back holding 150
      `iconask 23 0` and none of the four lines above (`VERIFIED.md`).
      The ring now counts a repeat instead of writing it, so the step
      reads as written. **On an older panel, the way to N is to LOAD an
      image and run MMLog before mounting it** — the flood is the Finder
      asking about a volume, so with no volume up there is none.
      **Opening the panel is not enough**, and MMLog says ".MacMount is
      not installed." until an image is loaded: the shipping panel opens
      the driver when an image is LOADED (decision 41), when one is
      mounted, and when one is expanded — never merely because the panel
      was opened. Only the drag-diagnostic build opens it at panel-open,
      and `mac/mm_cdev.c` says why. So the sequence that answers this step
      on any build is **load, then MMLog, then mount**.
- [ ] **Write `dist/MacMount.dsk` to an 800K floppy.** Double-density
      media, formatted 800K — the Plus cannot read a 1.4 MB disk. Put
      MMLog and one small image on it too.
- [ ] **Read that floppy back** before switching anything off.

Record: N **and what was installed on the machine when it was
measured**, the panel's version, and whether the drag-and-drop works here
(7.6.1 has a real Drag Manager; the Plus does not).

## Session 1 — the LC475 with the CD 300 on it

Three boots, and they do not need repeating. The drive is attached and
Apple's software is installed already — Boot A reads that driver's own
version and the byte it writes, so this session needs both in place and
never asked for a bare machine.

### Boot A — drive powered on, no disc in it

- [ ] **Run CDProbe. Write the report to the floppy.**
- [ ] Read off the report, and these are the numbers the whole family has
      been waiting for:
  - the **INQUIRY product string**. Expect `CD-ROM CDU-8003`.
  - the **firmware revision**, INQUIRY bytes 32–35. Apple's driver
    compares it against `1.9a`, and it is the only field any version of
    that driver looks at. Below it your drive gets capability word
    `$0C3C`; at or above it, `$1C3C`.
  - **MODE SENSE page `$30`, raw.** Expect the 22 bytes at reply+14 to
    read `APPLE COMPUTER, INC   `. **Nobody in this family has ever seen
    this reply from a real mechanism.**
  - the **`Apple CD-ROM` driver version**. It matters: 5.0.1 writes zero
    into the drive queue's disk-in-place byte where 5.4 and 7.5.3's write
    one.
  - **`diskInPlace` for every drive.** If the CD drive's is zero with a
    disc in it, the ordinary CDProbe will report "drive empty, skipped"
    for the table of contents and you need the variant binary. This is
    the only reason the variant exists.
  - **`Gestalt('CDfa')`.** Expect "not resident" — nothing of ours is
    installed yet. This is the instrument that later tells "CD File
    Access in front" from "CD File Access silently displaced".

### Boot A, continued — put a pressed data disc in

No restart. Insert the disc and run CDProbe again.

- [ ] Expect the drive queue entry to appear, and `csCode` 100 sub-types
      1, 2, 3 and 5 to answer off a real driver reading a real disc.
- [ ] **`csCode` 101 and 107** — these come off READ SUB-CHANNEL, they
      have been refused all four times they have ever been asked, and the
      code that unpacks either reply has never executed on any machine.
      Your drive can answer them.
- [ ] **Sub-type 5** is the multisession ask. Your drive's capability
      word has bit 10 set, so Apple's driver makes it.
- [ ] Repeat with each disc: the Macintosh or hybrid one, the audio one,
      the multisession one. One report each, renamed on the floppy before
      the next.
- [ ] **Play the audio disc with CD Player.** Nothing else in this plan
      does, and a result is routed for it at the foot of this file. That
      repository has no release for one reason: no real mechanism has
      ever answered it, and `csCode` 101 and 107 two bullets up are the
      calls it is built on. Yours is the first drive that can.
- [ ] **Try READING a CD-R.** The CD 300 is a 1993 two-speed mechanism
      and may simply refuse the dye, which is a result. It decides
      something wider than itself: a disc this house has not got — the
      multisession one, the Photo CD — can only ever be written on a
      modern machine and carried here, so a refusal means the disc list
      in the prerequisites is the whole disc list, for ever. Every
      session that wants one is this one and Session 2, and the drive
      leaves for the Plus after that, so the answer is worth nothing
      later than now.
- [ ] **Take the disc out and ask again.** Expect `offLinErr` (−65)
      rather than an eject: your drive's capability field says so. This is
      the media-change path CD File Access lists as needing hardware.

### Boot B — the drive powered off

One boot, two results, which is why it is worth its own restart.

- [ ] **Run CDProbe.** Apple's driver should decline to install for want
      of a mechanism.
- [ ] That gives the **system heap with Apple's DRIVER not installed**,
      against the figure Boot A already took — and the whole "wrong
      drive" chain in one report. Do not spend two boots on them.
- [ ] **It does not give the heap without Apple's CD software**, and the
      difference matters because that figure is this program's argument.
      Foreign File Access and its modules are extensions: they load at
      startup whether or not a mechanism ever answers, so they are
      resident in this boot too. The only thing that takes them out is
      moving them, which is Boot C.

### Boot C — CD File Access in front of the machine

- [ ] Put **CD File Access** in the Extensions folder, and **move Apple's
      four out of it**: Foreign File Access, ISO 9660 File Access, High
      Sierra File Access, Audio CD Access. Moving is enough; do not
      delete anybody's file.
- [ ] **This step fails silently if you skip the move.** There is one
      external-file-system hook and no chain, extensions load in catalog
      order — by name, so in practice alphabetical — and "CD File Access" sorts before "Foreign File
      Access" — so with Apple's still there the machine boots, mounts
      discs perfectly, and ours does nothing at all.
- [ ] Leave the `Apple CD-ROM` driver in place. It is the device driver
      and CD File Access does not replace it.
- [ ] **Restart. Run CDProbe first.** Expect `Gestalt('CDfa')` to answer
      with an address now. That is the difference between installed and
      displaced, and nothing on the screen says it.
- [ ] **Mount a pressed disc.** Expect the disc's own name, its files
      with their types, and a file that opens and reads. Then the audio
      disc: expect a volume of empty track files.
- [ ] **Write down what the system heap grew by.** Apple's four take
      about 140288 bytes at startup and ours asks 32768.
- [ ] **But the figure that is the argument is not this one.** 140288
      bytes is thirteen per cent of a 1 MB machine and nothing at all of
      a 12 MB one — and this machine's System 7 grows its system heap on
      demand where System 6 fixes it at boot, so what you measure here
      cannot be quoted as the cost. Take it anyway, because it is the
      same software and a second reading is cheap; the reading that
      settles anything is Session 2's, on the Plus.

## Session 2 — the Plus at 1 MB, with the drive

The most valuable machine you have, and the argument's home: 140288 bytes
is thirteen per cent of this machine.

- [ ] Boot System 6.0.8. Install the panel off the 800K floppy, and
      **take the one called `MacMount with dragging`** — the floppy
      carries both, and the plain `MacMount` is the build with no trap
      patches in it. The next step is the sender, and it is not in the
      plain one; a run that used the wrong file would find dragging
      quietly doing nothing and nothing on the screen would say why.
- [ ] **Mount an image. Open its window. Run MMLog.** Write down
      `open -32 N` again — this is the primary target, where the ceiling
      is `MM_DRVR_MAX_MOUNTS`.
- [ ] **Drag an image file onto the panel's window.** There is no Drag
      Manager here, so this is the sender that patches two traps and
      reads the Finder's selection out of its heap at offsets measured
      under emulation. It is the most "works by accident" thing in the
      program. Try two files in one drag.
      **THIS IS THE RUN THAT DECIDES WHETHER THE SECOND PANEL EXISTS**,
      so record it either way. Session 0 found dragging working on the
      LC475 with `MacMount.bin`, the build with no sender in it — which
      proves nothing, because 7.6.1 has a real Drag Manager and the
      receiver is in both builds (`VERIFIED.md`). Here there is no Drag
      Manager, so the sender is the whole mechanism and this is the only
      tier where the two panels differ in behaviour at all. If dragging
      works here, `MacMount-dragging.bin` is earning its place; if it
      does not, the case to ship one panel is made and it is a
      cross-repository change, because the UzTools Installer pins both
      by name and sha256 (decision 43).
      **For the A/B, install the plain `MacMount` afterwards** and drag
      onto it: it should do nothing at all. A sender that turns out to be
      unnecessary and a sender that is silently not running look
      identical from the other side.
- [ ] **Install Apple's CD-ROM software on this System 6 disk first** —
      5.1.1 from the kit, off a carry floppy. Session 1 met a machine
      that already had it; this one has never had any of it, and there is
      nothing to displace until it does. Take the heap figure before and
      after, which Session 1 could not take at all.
- [ ] **Attach the CD 300 and repeat Session 1's Boot C** on this
      machine: Apple's four in the System Folder against CD File Access
      alone, a pressed disc through each, and the heap figure for both.
      **This is the reading that is the argument** — the same one taken
      on the LC475 is a second opinion from a machine the number does not
      matter to.
- [ ] If you have a SCSI hard disk for the Plus, use it. A real SCSI disk
      on a real 68000 is the only thing that can produce a **completion
      arriving from a real interrupt on a 68000** — all three emulators
      finish every read inside the call, so that branch has never
      executed on hardware.

## Session 3 — the SE/30, only if something disagreed

Not a tier of its own. It is a 68030, so it cannot speak for the Plus on
alignment, and it runs the same Systems the LC475 does. Use it to repeat
anything that surprised you, and for images too big for an 800K floppy.

## Session 4 — the iMac G3, no drive

Zero risk, and it closes the claims that currently rest entirely on an
emulated G4.

- [ ] Install the panel — **off the share, because this machine has no
      floppy drive**, which makes it the one tier the carry floppies
      cannot serve. Mount an image **off the internal disk**, which
      is almost certainly HFS+. That exercises the Mac OS 9 route: there
      are no readable file control blocks there, so the file's extents
      come out of the volume's own catalog, found by file number.
- [ ] Mount an ISO image and let Apple's own ISO 9660 support claim it.
- [ ] Unmount by dragging to the Trash, and again with Put Away.
- [ ] Run MMLog and look at the `readnow` lines: a real ATA driver may
      defer where emulators complete inline.

## Session 5 — the LC475 on Mac OS 8.1

The only configuration in the house that can test MFS File Access at all:
Mac OS 8.1 removed MFS, and this is the only machine you have that runs
8.1 with a floppy drive attached.

- [ ] **Install Mac OS 8.1 — and understand what it costs before you
      do.** No step above does it, and it is not free: this machine is
      the 7.6.1 tier that Sessions 0 and 1 measured, and an upgrade in
      place ends that tier for good. Put 8.1 on its own volume and keep
      7.6.1 bootable, or finish every 7.6.1 question first and accept
      that none of them can be asked again.
- [ ] Get a **real MFS floppy**. An original 400K disk is the best
      sample. Failing that, write `fixtures/mfs_400k.img` to a 400K disk
      on the Plus or the SE/30 with Disk Copy.
- [ ] Install MFS File Access. Restart.
- [ ] **Insert the disk and read it.** Expect it to mount and list. Note
      that a disk present *at boot* is taken by the ROM before any
      extension runs, which is the case the extension's boot-time
      takeover exists for — so test both: inserted into a running
      machine, and present at startup.
- [ ] **Then, and only then, write to it.** Image the disk first. The
      shipped build is the read/write one, no emulator here has ever
      presented a floppy drive at all, and this is the only piece of the
      family that can damage somebody's data.

## Session 6 — the installer, last

By now you know the panel works when placed by hand, so anything that
goes wrong here is the installer's.

- [ ] On the Plus at 1 MB, with the Finder resident, run the UzTools
      Installer and install the panel. Its riskiest claim is that this
      exact machine has room for the copy.
- [ ] **Take the hand-installed panel out of the System Folder first.**
      Session 2 put one there, so what you would otherwise be testing is
      an installer replacing its own product — a fair test one day, and
      not the one this session exists for. Removing it also means a
      failure leaves a machine with no panel, which is the state that
      tells you the installer failed.
- [ ] Install CD File Access with it and check that Apple's four were
      moved aside. Then Put Back, and check they returned.
- [ ] Install MFS File Access with it and check that Apple's four were
      **not** touched.

## What this hardware cannot reach

- **A non-Apple mechanism being refused.** Your CD 300 is Apple-branded,
  so it passes Apple's vendor test by construction — it is the positive
  control. The negative one needs a second, junk SCSI CD-ROM drive, and
  that is the only gap in this plan that money closes.
- **Both mechanisms on the bus at once**, for the same reason.
- **CD File Access on Mac OS 8 or 9.** That route is read out of Apple's
  own example and has never been compiled. It is work, not a test.
- **A 512 KB machine under System 4.1**, which is the emulated floor.
  Your Plus at 1 MB is the primary target instead.

## Where the results go

- the panel, the driver, a mount, a drag, a mount slot count → this
  repository's `VERIFIED.md`
- anything CDProbe reported → CDdriver's VERIFIED.md
- a disc read through our translator → CD File Access's SPEC.md
- an MFS floppy → MFS File Access's VERIFIED.md
- an audio disc played → CD Player's VERIFIED.md
- the installer → the UzTools Installer's VERIFIED.md

Nothing may be marked run in any of them that was not run, and a claim
names the machine.
