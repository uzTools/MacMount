# PROGRESS

What has been built and, for each claim, what actually checked it. Read this
and `OPEN_ITEMS.md` at session start; `CLAUDE.md` holds the constraints and
the settled decisions and does not track state.

One rule: **nothing is listed here that has not been run.** "Compiles" is
not "works", and the difference has cost this project two afternoons.

---

## M0 — the portable core, host-testable

`src/`, `include/macmount.h`. C99, no Toolbox, no allocation anywhere.

- Format detection by content: raw images, Disk Copy 4.2, 2352-byte CD
  tracks, Apple Partition Maps, HFS, MFS, ISO 9660. Never by extension.
- ISO 9660 primary volume descriptor and directory records, byte-wise and
  both-endian aware.
- HFS and MFS master directory blocks; HFS extent records.
- Cue sheets.
- The virtual extent map, and `mm_map_locate` — the one function that runs
  in driver context.
- Shadow-file geometry, promotion, and the merge state machine, over
  injected block interfaces.
- A log ring for driver-context diagnostics.

**Checked by** `make test`: 272,169 checks over 20 committed fixtures,
green under ASan + UBSan + the alignment sanitizer, as a 32-bit build, and
on big-endian m68k under `qemu-m68k` (`make m68ktest`). The heaviest test
runs every fixture through detection at every prefix length with the buffer
allocated to the exact prefix.

## M1 — the driver skeleton

`driver/`. A `DRVR` that builds for m68k with all state in `dCtlStorage`.

**Checked by** `make m68k`, which enforces three things a compiler flag
cannot: the driver is linked twice at different addresses and the raw
binaries compared (no absolute addresses — a DRVR is never relocated); the
linked driver must have no `.data` or `.bss` (no A5 world); and the whole
core is linked against no library at all. `tools/check_driver.py` checks
the DRVR header is at offset 0 with the right flags and name.

## M2 — composition

`src/mm_compose.c`. HFS extent records to device byte ranges, then the
container map composed against them, so the driver gets absolute device
offsets and never needs the File Manager.

Settled here: `MM_MAX_EXTENTS` is about fragmentation, not formats. And an
image whose file is fragmented cannot always be mapped at all — see
`OPEN_ITEMS.md`.

**Checked by** `unit_compose.c`, which derives whether composition *ought*
to succeed rather than asserting a guess, and walks every block back to the
bytes it should name.

## M3 — the read path

`src/mm_transfer.c`. What the driver runs to service a read, including the
bounce buffer for device offsets that are not block-aligned.

**Checked by** `unit_transfer.c`: every image scattered across a synthetic
disk in one and three pieces, read back whole-volume and block-at-a-time at
two bounce-buffer sizes, every byte compared against the fixture. Every
skew from 0 to 511 gets its own read.

## M4 — verified on a Macintosh

`mac/mm_probe.c`, `tools/vmac/`. The host-side capture cannot be tested on
Linux: where a file physically lives comes from the File Manager and from
structures the OS owns.

The probe makes the machine the oracle. It captures the extents, composes
the map, then reads the same block two ways — through the File Manager at
a file offset, and through the host disk's driver at the composed device
offset — and compares. Nothing is asserted; if they disagree the map is
wrong.

**Checked on System 6.0.8, Macintosh Plus, 1 MB and 4 MB**, under Mini vMac:
62 blocks sampled across the volume agree, for a raw 800K HFS image and for
a Disk Copy 4.2 image.

## M5 — it mounts

The driver gained a mount interface: a Control call carrying the composed
map, the host driver and drive, and the write-protect flag. It allocates
nothing — the drive queue entry and the four flag bytes the Disk Driver
reads in front of it are fields of the block `Open` already reserved.
Eject genuinely unmounts, passing back `fBsyErr` from `UnmountVol` rather
than half-tearing-down.

**Checked on System 6.0.8, Macintosh Plus, 1 MB** (`make macprobe`): an
800K HFS image and a Disk Copy 4.2 image both mount, `PBHGetVInfo` reports
the volume name from inside the image, and the Mac's own File Manager opens
a file on the mounted volume and reads it back. Every byte of that goes
File Manager → `.MacMount` → the host disk's driver.

The Disk Copy case is the one worth having: its payload starts 84 bytes
into the file, so no block of that volume is device-aligned and every one
goes through the bounce buffer.

---

## What has NOT been run

Stated plainly, because the list above is only worth something if this one
is honest.

- **Any system but 6.0.8.** No System 7, 8 or 9 has been booted. The
  architecture says the middle layer is identical from 6 to 9.2.2; that is
  a design claim, not a result.
- **Real hardware.** Mini vMac only.
- **Writing.** No write has ever been issued to a mounted volume. The
  driver returns `wPrErr`, which is the read-only default and not a test of
  the write path, because there is no write path.
- **The shadow file** as anything but pure logic over injected interfaces.
- **ISO 9660 as a mounted volume.** Detection and parsing are tested; no
  ISO image has been mounted, because that needs Foreign File Access to
  attach to a synthetic drive queue entry and nobody has tried.
- **An image in more than three extents.** The probe reports
  `kMMErrFragmented` by name, which is correct behaviour and not a mount.
- **Asynchronous completion.** The driver's read is synchronous.
- **`.bin`/`.cue`** on a Macintosh. Composed and read on Linux only.
