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
| **panel** | either System, the same Macintosh Plus, booted with the **Finder** and driven by the mouse — System 6 at the 1 MB floor, System 7 at 4 MB | anything about being used: what the Finder does, what a click does, what is on the screen |

`ci.sh` runs host, qemu and link. The Mac tiers are `make macprobe` and
`make maccdev`, and are **not** in `ci.sh`: they need an emulator, a ROM
and a System image, none of which can be committed.

The panel tier is the only one with a Finder on the machine, and that is
what it is for. Every other tier runs as the boot shell with no desktop,
which is the right shape for questions about the map and no shape at all
for a control panel: what a panel is for is being clicked on, and what it
has to produce is a volume on somebody's desktop. Everything in the table
below that says "the Finder" was invisible until this tier existed.

The Sys 7 tier is the same emulated Macintosh Plus as the others — same
68000, same 128K ROM — with only the System changed, which is what makes a
difference between the two columns mean something. It runs at 4 MB because
System 7 will not boot in 1 MB; the floor target is unaffected and the
System 6 runs still happen there.

## Code

| | host | qemu | link | Plus |
|---|---|---|---|---|
| detection, all in-scope formats | ✓ | ✓ | ✓ | see below |
| the external file system hook is offered our drive | — | — | — | ✓ |
| ISO 9660 volume + directory parsing | ✓ | ✓ | ✓ | · |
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
| shadow geometry, promotion, merge | ✓ | ✓ | ✓ | · |
| capture and mount as one shared layer | — | — | ✓ | ✓ |
| the image file carried, parked and handed back once | — | — | ✓ | ✓ |
| the control panel | — | — | ✓ | ✓ |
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
| `cd_mode1_2352.bin` — Mode 1 CD track | 42/42, 1M | `-57` | — |
| `iso_basic.iso` — raw ISO 9660 | 42/42, 1M | `-57` | — |
| `mfs_400k.img` — synthetic MFS | 62/62, 1M | `-60` | — |

And on a volume whose free space was deliberately broken into 128 KB holes,
so the file lands in more runs than a file control block can hold:

### System 7.0.1, same machine

| image | runs | seams | mounts | file read back |
|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 1 | 0 | ✓ 4M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2, fragmented | 7 | 6/6 | ✓ 4M | ✓ |
| `iso_basic.iso` — raw ISO 9660 | 1 | 0 | `-58` | — |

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

### On a Macintosh, fragmented

| image | runs | blocks agree | seam blocks | deepest skew | mounts | file read back |
|---|---|---|---|---|---|---|
| `hfs_800k.img` — raw HFS | 7 | 62/62, 4M and 1M | 0 | 0 | ✓ 4M, 1M | ✓ |
| `dc42_800k.image` — Disk Copy 4.2 | 7 | 62/62, 1M | 6/6 | 0 | ✓ 1M | ✓ |
| `cd_mode1_2352.bin` — Mode 1 CD track | 5 | 42/42, 1M | 2/2 | 1568 | `-57` | — |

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

Its `-57` is `noMacDskErr` and says nothing about the map: the 42-block
comparison is what verifies the map, and ISO 9660 still needs something to
claim the volume (`OPEN_ITEMS.md` §2.3).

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

What is **not** here, and cannot be until Foreign File Access is on the
test volume, is an ISO 9660 volume actually mounting. That it should is
Apple's documentation composed with the measurement above, which is a
sound argument and not a result. `OPEN_ITEMS.md` §2.3.

**The image file the driver carries comes back exactly once.** Measured
on System 6.0.8 at 1 MB and on System 7.0.1, on a fragmented Disk Copy
image: the driver carried refNum 566 through the mount, the unmount
returned 0, the first ask gave back 566 and the second gave 0. The second
number is the one worth having — a reference number handed out twice is a
file closed twice, and by then it names whatever opened in between.

What that does **not** show is the file being closed. Nothing displays
it, and observing it from outside means deleting the image in the Finder
and watching it go. The driver half is measured; what the panel does with
the number afterwards is not. `OPEN_ITEMS.md` §2.6.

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
IODone rather than jumping to it. What is *not* proved is interrupt
level; see "Never run anywhere".

**`-60` is `badMDBErr`, and it says nothing about MFS.** That fixture is a
hand-written master directory block with no directory and no allocation map
behind it; it exists to exercise detection. The File Manager is right to
refuse it. MFS mounting is untested, not broken.

## The control panel

`make maccdev`, on a Macintosh Plus booted with the Finder and driven by
the mouse — **System 6.0.8 at 1 MB**, the floor target, with the Finder and
the Control Panel desk accessory in memory beside the panel; System 7.0.1
at 4 MB, which is the least it boots in. Every row is a photograph in
`build/vmac/panel-*.png`.

| | System 6.0.8, 1 MB | System 7.0.1, 4 MB |
|---|---|---|
| the panel appears, with its icon | ✓ | ✓ |
| items land inside the panel's area | ✓ | ✓ |
| Standard File chooses an image on another volume | ✓ | ✓ |
| the image is identified and described | ✓ | ✓ |
| the write checkbox is disabled, with the reason beside it | ✓ | ✓ |
| the selected path is displayed | ✓ | ✓ |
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
| a truncated volume name is shown with the full name beside it | ✓ | ✓ |
| MMLog finds the installed driver and shows its log | ✓ | ✓ |
| MMLog saves the log, and the file comes off the disk image | ✓ 18 lines | ✓ 17 lines |
| MMLog's Quit gives the Finder back | ✓ | ✓ |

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

**One `nrct` rectangle serves both systems**, and it is the System 6 one.
System 6 draws a cdev's items at their `DITL` coordinates inside the
Control Panel's own window, so they must start at x=87 to clear the icon
list; System 7 gives the panel a window of its own sized from the `nrct`
and translates the items by it, so the same 87 becomes the window's left
edge. Both measured. `CLAUDE.md`'s "design for the System 6 panel
rectangle, never the reverse" is now a result rather than an intention.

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
| a CD track | `cd_mode1_2352.bin` — identified, refused `-57` | — | `panel-sys6-cdmode12352-*` |
| a 1.4 MB floppy | `hfs_1440k.img`, raw HFS | — | `panel-sys6-hfs1440k-*` |
| a partition map | `apm_hfs.img`, the HFS partition | — | `panel-sys6-apmhfs-*` |
| an ISO 9660 volume | `iso_basic.iso` — identified, refused `-57` | — | `panel-sys6-isobasic-*` |
| an MFS volume | `mfs_400k.img` — identified, refused `-60` | — | `panel-sys6-mfs400k-*` |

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

**The CD track is identified and refused, and both halves are the point.**
The file is called `A Test.img` on the volume and the panel calls it a
"2352-byte CD track, ISO 9660, 42K" with the volume name `MACMOUNT TEST`
read out of the image, which is detection by content demonstrated through
the interface rather than in the core. Then Mount says "The system
refused: error -57" — `noMacDskErr`, the state `OPEN_ITEMS.md` §2.3
describes, reported by number instead of nothing happening.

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

**Two refusals, both by number and both after the image was identified.**
`iso_basic.iso` is described as "Raw image, ISO 9660, 42K" with the volume
name `MACMOUNT TEST` out of the image, and Mount reports "The system
refused: error -57" — `noMacDskErr`, the state `OPEN_ITEMS.md` §2.3 is
about. `mfs_400k.img` is "Raw image, MFS, 400K", volume `MFS Disk`, and is
refused `-60`, `badMDBErr`, which is the File Manager being right about a
hand-written master directory block with no directory behind it. Naming
the image and then the error is what makes a refusal actionable; the
alternative is a button that appears not to work.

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

**Every fixture a user could plausibly point the panel at has now been
clicked on.** What is left unclicked is `hybrid_apm_iso.img`, which the
probe tiers cover, `cd_mode2_2352.bin`, which is recognised and refused by
name and has no fixture story past that, and the deliberately malformed
ones, which are host tests and have nothing to show on a screen.

**What the panel needs from the image, and does not supply.** A System 6
Finder cannot create a desktop file on a read-only volume: it alerts and
puts the volume away again, exactly as it does with a real locked floppy.
Every image no Finder has ever written to hits this, which is every fixture
here. `tools/vmac/panel.py` gives the image one to begin with, by handing
it to the emulator as an ordinary writable floppy for a single boot. Mini
vMac will only take a raw image that way, so a Disk Copy 4.2 image has its
payload cut out, primed, and put back with the header's data checksum
corrected. An image made from a real disk already has one. See
`OPEN_ITEMS.md` §2.6.

## Never run anywhere

- **Writing.** No write has ever been issued to a mounted volume. The
  driver announces write protection and returns `wPrErr`, which is the
  read-only default, not a test of a write path — there is no write path.
- **Mac OS 8 or 9.** System 7.0.1 has now been booted and is a tier above;
  8 and 9 need a different emulator, and a period-style cdev under 9.2.2's
  Appearance Manager is still unverified — now that there is a cdev, that
  is a thing that can be run rather than a thing that cannot.
- **Real hardware.** Mini vMac only.
- **A completion arriving from a real interrupt.** The deferred branch
  has run (see "On a Macintosh" above), but the completion was delivered
  from application context: on this machine nothing can deliver one from
  an interrupt reliably. The logic is proved, the interrupt-level
  behaviour is not. `OPEN_ITEMS.md` §2.1.
- **An image in more than 64 runs, or one whose runs exceed the map.**
  Refused by name.
- **A fragmented image mounted from a multi-level extents tree.** The test
  volume's tree is one leaf deep; the index-node descent is covered on the
  host only.
- **`.cue` sheet parsing on a Macintosh.** The `.bin` was mounted by
  content detection; nothing has read a `.cue` on the Mac.
- **Writing from the control panel.** The checkbox has never been enabled,
  because `MM_WRITE_IMPLEMENTED` is 0 and there is no write path behind it.
  What the panel displays there is "this version cannot write to images",
  which is the reason that applies.
- **A log ring that has wrapped, on a Macintosh.** 224 bytes of 2048 is
  the longest a run has produced. The display's dropped fragment and its
  newest-lines tail are `mm_log_tail`, tested on the host and under
  qemu, and never seen on a machine.
- **Two volumes mounted at once.** One at a time is all
  `MM_DRVR_MAX_MOUNTS` allows, and mounting a second *after* the first is
  gone is now run on a machine — but nothing has asked for two.
- **An image chosen through the panel on a volume that is not the one
  Standard File opens on.** Both images in a run sit on `MMTest`, so the
  second choice never changes volume.
