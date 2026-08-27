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

`ci.sh` runs host, qemu and link. The two Mac tiers are `make macprobe`
and are **not** in `ci.sh`: they need an emulator, a ROM and a System
image, none of which can be committed.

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
| asynchronous read, completing deferred | — | — | ✓ | · |
| composition to device offsets | ✓ | ✓ | ✓ | ✓ |
| read path, incl. bounce buffer | ✓ | ✓ | ✓ | ✓ |
| shadow geometry, promotion, merge | ✓ | ✓ | ✓ | · |
| driver invariants (PIC, no A5, no libc) | — | — | ✓ | — |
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

**`-60` is `badMDBErr`, and it says nothing about MFS.** That fixture is a
hand-written master directory block with no directory and no allocation map
behind it; it exists to exercise detection. The File Manager is right to
refuse it. MFS mounting is untested, not broken.

## Never run anywhere

- **Writing.** No write has ever been issued to a mounted volume. The
  driver announces write protection and returns `wPrErr`, which is the
  read-only default, not a test of a write path — there is no write path.
- **Any system but 6.0.8.** No System 7, 8 or 9 has been booted. That the
  virtual-volume layer is identical from 6 to 9.2.2 is a design claim in
  `CLAUDE.md`, not a result.
- **Real hardware.** Mini vMac only.
- **An asynchronous read that is still outstanding when Prime returns.**
  The driver services reads asynchronously and that path is the one that
  runs — the counters read back `sync 0`, so nothing fell back — but
  Mini vMac's disk driver completes inside `PBReadAsync` every time
  (`inline 6, deferred 0`). So the branch where Prime returns
  `MM_DRVR_IN_PROGRESS`, the stub returns with RTS, and a completion
  fires later from an interrupt has **never executed**. It is also the
  branch whose failure mode is a hung machine. `OPEN_ITEMS.md` §2.1 has
  what would reach it.
- **An image in more than 64 runs, or one whose runs exceed the map.**
  Refused by name.
- **A fragmented image mounted from a multi-level extents tree.** The test
  volume's tree is one leaf deep; the index-node descent is covered on the
  host only.
- **`.cue` sheet parsing on a Macintosh.** The `.bin` was mounted by
  content detection; nothing has read a `.cue` on the Mac.
- **The control panel.** Does not exist.
