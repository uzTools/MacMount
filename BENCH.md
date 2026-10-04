# BENCH.md — the hardware sessions, in order

The plan for running this on real Macintoshes. Sessions are in order; each
leaves the next a machine you can trust.

**Results do not go in this file** — they go in the repository the run is
about (the list at the foot). Every "expect" is a **prediction**, read off
an emulator or somebody else's code; a machine that disagrees is the
result, not a fault. Where the day contradicts a step, fix the step here.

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

- [x] **CDProbe**, both binaries — ordinary and the empty-drive-skip
      variant. Which you need is decided in Session 1 and you cannot build
      the other there.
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
- [ ] **The siblings' binaries** — CD File Access (Sessions 1, 2), MFS
      File Access (5), UzTools Installer (6), CD Player (1). None is built
      here, and only the LC475 writes floppies.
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
      the machine, into the System Folder. Not the installer — that is
      Session 6.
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

Three boots. The drive is attached and Apple's software installed already.

### Boot A — drive on, no disc

- [x] **Run CDProbe, report to the floppy.** *Ran 2026-10-01 — the report
      is in CDdriver's `VERIFIED.md`. `Apple CD-ROM` 5.3.3 writes **1**
      into `diskInPlace`, so **the ordinary build is the right one and the
      variant is not needed**. Section 9 was NOT armed, so the three SCSI
      items below are still unmeasured.* Read off:
  - **INQUIRY product string.** *Measured 2026-10-02:* **`MATSHITA`
    `CD-ROM CR-8005  `** — **not** the `CD-ROM CDU-8003` this file
    predicted. An Apple-badged enclosure does not tell you the mechanism
    inside it.
  - **firmware revision**, bytes 32–35. Apple's driver compares against
    `1.9a`: below it the drive gets `$0C3C`, at or above `$1C3C`.
    *Measured: `2.0h`, so this drive gets `$1C3C`* — multisession bit set.
  - **MODE SENSE page `$30`** — *answered:* **`APPLE COMPUTER, INC   `**
    at reply+14, the first time any real mechanism has shown it to this
    family. Apple's driver would accept this drive.
    **These three need section 9 ARMED** — at the end of the run, click
    inside the `ISSUE SCSI COMMANDS` box at the bottom. Clicking anywhere
    else, or any key, finishes without touching the bus.
  - **`Apple CD-ROM` version** — 5.0.1 writes 0 into disk-in-place where
    5.4 and 7.5.3 write 1.
  - **`diskInPlace` for every drive.** Zero with a disc in → you need the
    variant CDProbe. That is the only reason it exists.
  - **`Gestalt('CDfa')`** — expect "not resident".

### Boot A continued — insert a pressed data disc

- [x] No restart. Run CDProbe again. Expect the drive queue entry, and
      `csCode` 100 sub-types 1, 2, 3, 5 answered off a real disc. *Ran:
      drive 4 `.AppleCD` appears only with a disc in; type 1, 5, 6 and 4
      all answered; the disc read back as ISO 9660, volume `STILLLIFE_1`.*
- [x] **`csCode` 101 and 107** — READ SUB-CHANNEL. Refused all four times
      they had ever been asked; the unpacking code had never run.
      ***ANSWERED, 2026-10-01 — the first time anywhere in this family.***
- [x] **Sub-type 5**, the multisession ask — answered, and on the
      CD-Extra it answers **2 sessions** where every single-session disc
      answers 1.
- [x] **Repeat per disc** — done, five discs, one report each
      (CDdriver's `VERIFIED.md` and its `reports/`).
- [ ] **Play the audio disc with CD Player** — **ours**, the sibling, not
      Apple's. Apple's Audio CD Player has played the disc (2026-10-02),
      which proves the drive and the mechanism; it does not exercise one
      line of CD Player, the repository with no release because nothing
      has ever answered it. `csCode` 101 and 107 — the two calls it is
      built on — now answer on real media, so this is the run worth
      making.
- [x] **Try reading a CD-R.** *It reads them* (2026-10-02). So the disc
      list is **not** fixed: a multisession or Photo CD disc can be
      written on a modern machine and carried here.
- [ ] **Take the disc out and ask again.** Expect `offLinErr` (−65), not
      an eject.

### Boot B — drive powered off

- [x] **Run CDProbe. Apple's driver should decline to install.** *Ran
      2026-10-02 — it does, and the drive must be off **at startup**.*
      `.AppleCD` is absent from the unit table, opening it by name is
      `refused, err -43` (`fnfErr`), `named drivers` is 23 against 24.
- [x] **Gives the heap without Apple's DRIVER**, against a drive-on boot:
      zone 4200752 with it, **3981248 without — about 219 KB**. An
      estimate, not a measurement: two runs in the same configuration
      differ by 62 KB on their own, so repeat it if the number is ever
      load-bearing. It still does **not** give the heap without Apple's
      CD software — the translators are extensions and load regardless.
      Only Boot C moves those.
- [x] **SWITCHING THE DRIVE OFF IS NOT THIS TEST.** Done without a
      restart, the driver that installed at the previous boot stays
      resident — in the unit table, opening fine, `named drivers` 24 —
      and only loses its drive queue entry. It is a real result about a
      disappearing mechanism and it is not this step; a session that
      conflates them concludes the opposite of the truth, which is what
      happened here first.
- [x] *And armed, the bus census shows **target 3 gone** while 2 and 6
      are unchanged, so section 9 is reading the bus rather than a table
      somebody else built.*

- [x] **RESTART WITH THE DRIVE ON BEFORE BOOT C.** Apple's driver binds to
      the mechanism **once, at startup**, in both directions: switching
      the drive on after a drive-off boot installs nothing, and a disc
      then spins for ever without mounting — a failure that looks exactly
      like broken hardware. *Measured 2026-10-02; the front eject button
      working is the signature of a mechanism no driver owns.*

### Boot C — CD File Access in front

- [ ] Put **CD File Access** in Extensions and **move Apple's four out**:
      Foreign File Access, ISO 9660, High Sierra, Audio CD Access. Move,
      do not delete.
- [x] **The AppleShare hang is FIXED** (2026-10-03). It was CD File
      Access chaining its `ToExtFS` decline with a `jsr` instead of a
      `jmp`, putting a return address on the stack the File Manager had
      not put there; `MACOS-NOTES.md` has it as a platform fact. **Boot C
      is unblocked.** What follows is the history, kept because the
      bisection is the useful part:
      An AppleShare mount hung it — with Apple's four present and with them removed,
      and with a build whose hook answers **nothing at all**, so no code
      of CD File Access's need run for it to happen. Four boots bisected
      it on 2026-10-02.
- [x] **AND THE HOOK IS NOT CD FILE ACCESS'S DOOR ON THIS MACHINE ANY
      MORE** (2026-10-03, same day, later). That program now registers
      with the File System Manager where there is one and does not write
      `ToExtFS` at all, chosen by `Gestalt('fsm ')` — which answers 294
      here. So on the LC475 it takes the other door, and the hang the
      bullet above describes has nothing left to happen through.
      **It is a prediction until this bench says otherwise**, and the
      reading that settles it is one line of `CDFA Report`: `door` says
      `2  FSM, ToExtFS untouched`, and `ToExtFS` beside it should hold
      whatever it held with nothing of ours installed — `$00BCE9C4`.
      *Two guesses in the bullet above were measured and are wrong, and
      they are corrected here rather than deleted because the next
      session will otherwise make them again.* **FSM's dispatcher does
      NOT own `ToExtFS`:** on a bare System 7.5.3 with an FSM answering
      292, the hook holds −1, and what holds it on a machine with Apple's
      CD package is Apple's CD package. And the design change was made
      for the other reason — one address and no chain means standing
      there makes you liable for whoever else is behind it — rather than
      because FSM was the occupant.
      *MacMount is unaffected* and never was — it installs no external
      file system at all.
- [ ] **DO NOT SKIP THE MOVE, AND REGISTERING WITH FSM DID NOT CHANGE
      THAT.** It was the obvious hope — two translators, routed by file
      system ID, nobody displaced — and it is measured false: with CD
      File Access registered as an FSM component and Apple's package
      left in Extensions, **`ToExtFS` is asked first and FSM is never
      reached.** Ours came back installed, enabled, listed by FSM, and
      asked precisely nothing; Apple's mounted the disc. System 7.5.3
      under emulation, one run apart from the run where the move was
      made and ours mounted it.
      *The direction of that is the right way round* — a machine that
      gains Apple's package falls back to the mature implementation
      rather than to a young one — but it means this step stands exactly
      as written, on every System.
- [ ] **It does not fail silently.** Tried on
      2026-10-02 with Apple's four left in place:
      the machine booted, AppleShare connected to the NAS and listed its
      shares, and **the moment the volume would have appeared on the
      desktop it hung**, wall switch to recover. An AppleShare volume is
      an external file system volume — CDProbe shows `.AFPTranslator`
      with `FSID 1` — so AFP mounts traverse the same one-address
      `ToExtFS` hook, and two translators in it is not a configuration
      anybody has made work. CD File Access's `SPEC.md` has what is known
      and the two boots that would localise it.
      *What was expected instead*, and is still what happens to DISCS:
      one hook, no chain, catalog order, "CD File Access" sorts first and
      Apple's displaces it, so the machine mounts discs perfectly using
      Apple's and ours does nothing.
- [ ] **Run `CDFA Report` before connecting to anything**, in whichever
      configuration you are testing. It reads `ToExtFS` and says what is
      in it and what it is chained to, which is the only thing that can
      say whether ours is live or orphaned.
- [ ] Leave the `Apple CD-ROM` driver alone. It is the device driver.
- [ ] **Restart, CDProbe first.** Expect `Gestalt('CDfa')` to answer with
      an address — installed versus displaced, which nothing on screen
      says.
- [ ] **Mount a pressed disc** — name, files, types, a file that opens.
      Then the audio disc: a volume of empty track files.
- [ ] **Heap growth.** ~140288 bytes at startup, reserved by **Foreign
      File Access alone** — the other three carry no `sysz` — against
      32768 asked by ours. Take it, but **the reading that settles it is Session
      2's** — System 7 grows its heap on demand.

## Session 2 — the Plus at 1 MB, with the drive

The argument's home: 140288 bytes is thirteen per cent of this machine.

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
- [ ] **Attach the CD 300 and repeat Boot C here**: Apple's four against
      CD File Access alone, a pressed disc through each, heap for both.
      **This is the reading that is the argument.**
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

## Session 5 — the LC475 on Mac OS 8.1

The only configuration in the house that can test MFS File Access: 8.1
removed MFS, and this is the only 8.1-capable machine with a floppy drive.

- [ ] **Install 8.1 — on its own volume.** An upgrade in place ends the
      7.6.1 tier Sessions 0 and 1 measured, for good.
- [ ] **Get a real MFS floppy.** An original 400K disk is best; failing
      that write `fixtures/mfs_400k.img` on the Plus or SE/30.
- [ ] **Install MFS File Access. Restart.**
- [ ] **Insert and read it** — both ways: inserted into a running machine,
      and present at startup. A disk present at boot is taken by the ROM
      before any extension runs.
- [ ] **Then, and only then, write to it.** Image the disk first. The
      shipped build is read/write, no emulator here has ever presented a
      floppy drive, and this is the only piece of the family that can
      damage somebody's data.

## Session 6 — the installer, last

By now the panel is known to work when placed by hand, so anything wrong
here is the installer's.

- [ ] **Take the hand-installed panel out of the System Folder first** —
      otherwise it is an installer replacing its own product, and a failure
      would not leave the machine with no panel.
- [ ] **Run the UzTools Installer on the Plus at 1 MB**, Finder resident.
      Its riskiest claim is that this machine has room for the copy.
- [ ] **Install CD File Access with it**; check Apple's four moved aside.
      Put Back, check they returned.
- [ ] **Install MFS File Access with it**; check Apple's four were **not**
      touched.

## What this hardware cannot reach

- **A non-Apple mechanism being refused** — your CD 300 is the positive
  control by construction. The negative one needs a second, junk SCSI
  drive. The only gap money closes.
- **Both mechanisms on the bus at once**, same reason.
- **CD File Access on Mac OS 8 or 9** — read out of Apple's example and
  never compiled. Work, not a test.
- **512 KB under System 4.1** — the emulated floor. Your Plus at 1 MB is
  the primary target instead.

## Where the results go

- panel, driver, mount, drag, mount slot count → this repository's
  `VERIFIED.md`
- anything CDProbe reported → CDdriver's `VERIFIED.md`
- a disc through our translator → CD File Access's `SPEC.md`
- an MFS floppy → MFS File Access's `VERIFIED.md`
- an audio disc played → CD Player's `VERIFIED.md`
- the installer → the UzTools Installer's `VERIFIED.md`

Nothing may be marked run that was not run, and a claim names the machine.
