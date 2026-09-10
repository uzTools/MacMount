# CD File Access — what it has to do

**This document does not belong to MacMount.** It is the seed for a
sibling repository and it moves there when that repository exists; it is
parked in `docs/` rather than at the top level because MacMount's own
document set is seven files and `START-HERE.md` routes them, and an
eighth would have to be kept true by every session for ever.

A sibling is a separate program, not a shared library. No source is
shared with MacMount, nothing is built or versioned with it, and the two
meet where Apple's three files and MacMount meet today: at a drive queue
entry. Named, never linked.

- Name: **CD File Access**. Not "ISO 9660 File Access", because it also
  reads High Sierra; not a `Mac` prefix, because it lives in the
  Extensions folder beside Apple's own and **MFS File Access** is the
  sibling that already made that choice. It sits correctly next to
  Apple's real `Audio CD Access`.
- C symbol prefix: `cdfa_` for functions, `CDFA` for types.
- What it replaces, all three with one file: **Foreign File Access**,
  **ISO 9660 File Access**, **High Sierra File Access**.
- What it does **not** replace: `Apple CD-ROM`, or whatever device driver
  presents the drive. This is the format layer.

## Why it is worth writing

Measured on an emulated Macintosh Plus at 1 MB, reading `LMGetSysZone`
back through MacMount's driver log:

| | `sysz` | system zone | growth |
|---|---|---|---|
| bare System Folder | — | 142272 | — |
| Foreign File Access | 156672 | 282560 | **140288** |
| MacMount's control panel | 20480 | — | 4096 |

The Start Manager grows the system heap by the value minus 16384, flat.
So Apple's package costs **140288 bytes of a 1 MB machine's RAM, at
boot, whether or not a disc is ever mounted** — about thirteen per cent
of the machine — where MacMount's whole driver, eight mount slots,
twenty-four rows, a log ring and a bounce buffer cost 4096.

**The trap to avoid:** on a floor machine, Foreign File Access's
over-reservation is what makes MacMount's eighth mount slot fit. Removing
it removes that room too. A replacement is only a win if what it asks for
is much smaller, and the run that proves it is a floor machine with ours
installed and Apple's absent.

## The interface

**System 6 and 7: `ToExtFS` at `$03F2`.** The File Manager jumps there
when it meets a volume it does not recognise.

**It is one address and not a chain.** Whatever was there is displaced.
Anything installed in front of Apple's must save the previous value and
call on to it, or the volume that would have mounted does not — measured:
a stub that declined instead of chaining made an ISO refuse on a machine
that had Foreign File Access installed.

**On entry:** `A0` is the parameter block. `D0` is **not** a routine
selector — it arrives as `extFSErr` (−58) on every ordinary trap, and
carries the routine selector only on the dispatch traps `$A260` and
`$A060`. **Which call it is comes from `ioTrap` in the parameter block**
and from nowhere else. Keying a table on `D0` alone collapses fifteen
different `_HFSDispatch` calls into one row that names the trap and not
the call.

**On exit:** the result in `D0`, and **every other register as it came
in.** Two of these were learned by breaking them:

- `A0` must still point at the parameter block. System 6.0.8 does not
  notice a corrupt one; System 7.0.1 turns the mount into `paramErr`
  (−50), which reads as "the driver is broken" and means "you corrupted
  my register".
- `A1` and `D1` carry something too. A tap that borrowed them before
  chaining mounted the volume, and then Apple's own translator answered
  `−120` to every call after it: a volume that named itself correctly,
  reported the right size and had an empty root. What the File Manager
  puts in those registers is not established here; that something is
  there, is.

**Mac OS 8.1 and 9.2.2: the File System Manager instead.** Apple's
Foreign File Access is *not* on FSM's list — it is a `ToExtFS` client of
its own. Mac OS 9's own ISO 9660 support **is** an FSM component, and is
the working example of the shape to copy. A file system is installed
switched **off** and switches itself on with `SetFSInfo` once its code is
resident; `InstallFS` returns `noErr` either way and the enable bit is
simply not stored.

## The call surface

Measured with a pass-through tap in `ToExtFS` in front of Apple's own,
recording each call and its answer and handing it on. Six runs: System
6.0.8 and System 7.0.1, a root-only ISO and one with a directory in it,
each mounted, its window opened and a document double-clicked. Every trap
word and selector below is decoded from Retro68's `Multiverse.h`.

### Sixteen calls it must serve

| trap | call |
|---|---|
| `$A00F` | `_MountVol` |
| `$A007` | `_GetVolInfo` |
| `$A207` | `_HGetVInfo` |
| `$A00C` | `_GetFileInfo` — **indexed**, `ioFDirIndex` 1..n |
| `$A20C` | `_HGetFileInfo` |
| `$A000` | `_Open` |
| `$A200` | `_HOpen` |
| `$A20A` | `_HOpenRF` |
| `$A002` | `_Read` |
| `$A001` | `_Close` |
| `$A011` | `_GetEOF` |
| `$A044` | `_SetFPos` |
| `$A013` | `_FlushVol` |
| `$A260`/48 | `PBHGetVolParms` |
| `$A260`/32 | `PBDTGetPath` |
| `$A260`/43 | `PBDTFlush` |

### Seven it may refuse, and both Finders carry on

| trap | call | answer |
|---|---|---|
| `$A260`/9 | `PBGetCatInfo` | `−43` |
| `$A260`/35 | `PBDTGetIcon` | `−43` |
| `$A260`/36 | `PBDTGetIconInfo` | `−43` |
| `$A260`/39 | `PBDTGetAPPL` | `−50` |
| `$A260`/22 | `PBResolveFileIDRef` | `−50` |
| `$A060`/46 | `PBDTOpenInform` | `−50` |
| `$A060`/63 | *(not named in `Multiverse.h`)* | `−50` |

Apple's translator refuses all seven and the window still draws, the
files still list with generic icons, and "the application is busy or
missing" is the right answer to double-clicking a document whose creator
is not on the disc. **The seven are the expensive ones** — a catalog call
and the Desktop Manager's icon and application-lookup side. They are not
function to be sacrificed; they are function Apple's own does not
provide.

### A directory costs nothing extra

`fixtures/iso_nested.iso` has a folder in it. Both Finders open it and
list what is inside, and **neither asks for a call outside the set** —
System 6 the same fifteen, System 7 eleven, all already in the union.
`PBGetCatInfo` is refused nine and twelve times and the folder still
opens. Whatever a Finder enumerates a subdirectory with on a foreign
volume, it does not reach `ToExtFS`.

## The `AA` extension is not optional

An ISO 9660 file has a Macintosh type and creator only if the disc
carries Apple's `AA` entry in the directory record's System Use area
**and the translator reads it**. Apple's does.

The System Use area begins at the next **even** offset after the name —
the pad byte is there to align it, not to make the record even. The
version 2 entry is fourteen bytes:

```
41 41   0e   02   54 45 58 54   4c 4d 41 4e   41 00
'A''A'  len  ver    type          creator     Finder flags
```

There is no system-use ID byte in version 2; assuming one puts every
field one byte out and still plausible. The layout was read off a real
disc — *Let's Explore The Farm (Windows/Macintosh)*, `THE_FARM.ISO`,
through HTTP range requests at sector 16 and at its root — and then
**confirmed by round trip**, which is the better authority: a fixture
carrying the deliberately unreal codes `MMTY`/`MMCR` came back through
Apple's translator as `MMTY`/`MMCR`. An echo of those cannot have come
from a default.

**It is cheap function.** Fourteen bytes at a known offset. This is the
opposite of what was feared when the extension looked like it might be
where Apple's kilobytes went.

## What has not been measured

Everything above came from MacMount's synthetic drive queue entry. Four
things a real drive adds that no run here could have produced:

- **Device block size.** MacMount presents 512-byte logical blocks and
  Foreign File Access is content with them — a 2048-byte block is four of
  ours. A real drive's are 2048. This is the first place code that works
  on an image fails on hardware. See the hazard below.
- **Media change.** A real disc is ejected, swapped and goes offline;
  a synthetic one never does. `offLinErr`, disk-switched handling and
  `_Eject` are a whole class of call the tap could not record because the
  condition never arose.
- **Multisession.** On an image the last session is found by parsing. On
  hardware it comes from a control call to the drive.
- **Audio and mixed-mode discs** presented by a real drive with a real
  table of contents.

And one inside the format: **a resource fork in the ISO tree.** A v2 `AA`
has no room for one, and every entry on the real disc examined is
fourteen bytes — its Macintosh half is an HFS partition, which is the
ordinary shape of a hybrid and which never involves this translator at
all. Not proof that no disc does it.

## The hazard: 2048 is a disc's number, not a fact

**This has already cost this project once, on a real disc.** MacMount
refused `fixtures/real/imac-cards-casino.bin` on one line:

```c
if ((startBytes % info->dataLength) != 0)
    return kMMErrUnsupported;
```

justified in its own comment by "for a 2352-byte track it holds because a
CD's device block size is 2048, which divides its payload exactly". An
**Apple Partition Map counts in the device block size its own driver
descriptor record declares**, which is the disc's number and not the
ripper's — Toast 3.0 wrote **512**, the partition carries the name "Toast
3.0 PPC HFS Builder", so `Apple_HFS` begins at block 9, which is byte
4608, and 4608 % 2048 is 512. The partition starts *inside* a payload.
MacMount's fix was to split the address into a whole-sector offset and a
skew (`PROGRESS.md` M81).

The general form, and the one to carry into this program: **any place
that assumes 2048 is a place a real disc will contradict.** MacMount's
`kMMPresentedBlockSize` was kept a named constant rather than folded into
the code for exactly this reason, with the note that "the next translator
to meet this driver may not be that one". This is that translator.

## The conformance harness already exists

`mac/mm_extfs.S` on branch `spike/extfs-selectors` carries two taps and
`tools/vmac/tapfinder.py` drives one:

- a **transient** tap, C-backed, for calls the installing application
  makes itself;
- a **resident** tap — no C, no globals, code and table in one
  PC-relative region copied into a system heap block — which outlives the
  application, so MacMount's probe can install it, mount, quit to the
  Finder, and be launched again to read the table back. The block is
  found again through `ToExtFS` itself: the hook address plus a fixed
  distance is the data area, and its first long is a magic.

**Use it as a differ.** Run Apple's behind the tap on a disc, run CD File
Access behind the tap on the same disc, and compare the two tables call
for call. A translator that answers a call Apple's refuses, or refuses one
Apple's answers, has diverged in a way a screenshot will not show — which
is the failure mode of this whole class of program: a volume that mounts,
names itself correctly, reports the right size, and is quietly wrong.

## Provenance

Everything stated as measured here was run on `spike/extfs-selectors`, and
each commit carries its own runs:

- System 6.0.8 and System 7.0.1, Macintosh Plus, Mini vMac, with Apple's
  three files installed
- `fixtures/iso_basic.iso`, `fixtures/iso_nested.iso`,
  `fixtures/hs_basic.iso`, `fixtures/iso_appleext.iso`
- `THE_FARM.ISO` read remotely by HTTP range request, never downloaded

Nothing here has run on real hardware, and nothing here has run on a real
CD drive.
