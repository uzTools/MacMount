# Decisions

Why MacMount is the way it is: every settled decision, by number, with
what forced it and the measurements and values that would otherwise read
as a violation. **Do not relitigate them.** The Contents below is the
one-line index; read an entry before changing what it governs. A
decision changes only when the maintainer rules, and then this file
changes in the same commit (decision 29). Never read this file whole:
the Contents, or `python3 tools/doc_index.py DECISIONS.md <words>`,
gives an entry's line and length. There is no
decision 26.

## Contents

- 1. Read-only by default (amended by 35: no writable mount offered)
- 2. Announce protection: writeProt and wPrErr
- 3. A disabled control shows its reason
- 4. Read-only-ness follows the file system, not the container
- 5. The write choice is never sticky
- 6. Real writes go to a shadow file (parked, 36)
- 7. The shadow is preallocated (parked)
- 8. Cluster size from FreeMem at mount (parked)
- 9. First write to a cluster promotes it (parked)
- 10. The shadow fingerprints its base (parked)
- 11. Merging is resumable (parked)
- 12. Divergence disables features; never two implementations of a function
- 13. Probe capabilities, never version numbers
- 14. One path now; the panel no longer displays it (amended 2026-12-01, 2026-12-20)
- 15. Displayed volume names are not identifiers
- 16. Present the volume as ejectable
- 17. Writing matters most for floppies
- 18. Eject unmounts and removes the drive queue entry (narrowed by 33)
- 19. An incomplete capture refuses by name, never truncates
- 20. Change the map's unit; never add a structure beside it
- 21. When the OS will not answer, read the disk through the driver's path
- 22. Every walked record is checked against what it continues
- 23. A data property may branch a function, not fork it
- 24. Verify the case, not the average
- 25. A remedy failing with the problem is a fallback, not the fix
- 27. The byte is measured — diskInPlace is 2, and an eject keeps the disk in
- 28. The panel remembers nothing it displays (narrowed by 41)
- 29. CLAUDE.md and DECISIONS.md change with the model, in the same commit; neither tracks state
- 30. The user picks the cue sheet; the sheet names its image
- 30a. A derived sibling sheet is a candidate, checked, never believed
- 31. Present what a Macintosh CD drive would have
- 32. The shadow is the volume's size, preallocated, contiguous if possible (parked)
- 33. The caller unmounts; the driver tears down; nothing calls back into the driver
- 34. The floor is a budget; resident growth gets a floor run first
- 35. Read-only status is the image file's locked bit; a mount locks it, and only our own lock is cleared
- 36. Unreachable code costs system heap; writing's wiring is out
- 37. Read the catalog from disk, found by CNID, when FCBs are gone
- 38. HFS+ as host everywhere; inside an image only where the File Manager reads it
- 39. Look for known things only behind a check the wrong thing fails
- 40. The panel is a list; mount capacity is asked of the machine (ceiling 8 mounts, 24 rows)
- 41. The loaded list lives in the driver: location and identity, nothing displayed
- 42. Map-sized memory is the caller's, never the stack
- 43. Installing is a separate program; dist/ current before a tag; one panel ships
- 44. Bytes known but absent are a fill extent, inside the map
- 45. Confirm a guessed geometry far enough in that a wrong one fails
- 46. Evidence at the end of a file is asked first
- 47. A segmented NDIF is a reader over the concatenation
- 48. A volume spanning track files is joined by its sheet, then re-detected
- 49. No external file system here; Foreign File Access's cost is a floor fact
- 50. The panel expands a compressed image into a file the user names
- 51. A compressed image mounts through the panel's decoder block, not the driver
- 52. A MOOF decodes per track; a missing sector stays missing; it behaves as the real floppy
- 53. An image on an AppleTalk file server is read through `.XPP` — experimental
- 54. A mounted image draws our icon: one bit everywhere, colour where Icon Services asks
- 55. What is known to be an image loads; whether it mounts is the machine's answer
- 56. The image file is open for exactly as long as its volume is mounted
- 57. The driver is opened at startup, by the panel file's own INIT
- 58. A dropped volume is made into an image: read through its driver while mounted, one bit different
- Scope: the reasoning behind each format line

## 1. Read-only by default (amended by 35: no writable mount offered)

**Read-only by default, always.** Mounting read/write dirties an image
   even when the user touches nothing: HFS rewrites the MDB, the Finder
   writes window positions and updates the Desktop DB. *Amended by
   decision 35: the checkbox is no longer an opt-in of ours but the image
   file's own locked bit, and this build does not offer a writable mount
   at all. The reasoning above is why.*

## 2. Announce protection: writeProt and wPrErr

**Announce the protection, don't just refuse writes.** Set `writeProt`
   in `DrvSts` *and* return `wPrErr`. The announcement is what makes the
   File Manager mark the VCB read-only at mount time and skip rewriting
   the MDB.

## 3. A disabled control shows its reason

**The write checkbox is disabled for many reasons, not just a locked
   file:** locked host volume, network share without write access, file
   open elsewhere, intrinsically non-writable format, a layout the extent
   map cannot describe. **Always display the reason next to the disabled
   control.** Fragmentation is not one of them any more (decision 20), and
   a reason that no longer applies is worse than a missing one. *It is now
   disabled always, for one reason — decision 35 — but
   `mm_mac_capture_denial` still computes every one of these for the day
   writing returns, for MMProbe, which is the one caller that shows it.*

## 4. Read-only-ness follows the file system, not the container

**Read-only-ness follows the file system being exposed**, never the
   container format or the extension. An `.iso` containing an HFS
   partition exposes a writable HFS volume. ISO 9660 has no allocation
   bitmap and no replacement structures, so it is read-only as a file
   system.

## 5. The write choice is never sticky

**The write choice is never sticky per image.** A remembered
   "read/write" flag is exactly the mechanism that causes the accident we
   are preventing.

## 6. Real writes go to a shadow file (parked, 36)

**Shadow file for real writes:** writes land in a side file, the
   original is never opened for writing during the session. Merging is a
   deliberate, named, discardable action.

## 7. The shadow is preallocated (parked)

**The shadow file is preallocated to the exact size of the volume**,
   via `PBAllocContig` — a volume-bitmap operation, near-instant. Virtual
   block N lives at block N of the shadow, and the only structure beside
   it is a presence bitmap. The preallocation removes the growing-
   structure problem by construction. *Amended by decision 32 in two
   measured places: the size is the volume's rather than the file's, and
   contiguity is preferred rather than required.*

## 8. Cluster size from FreeMem at mount (parked)

**Cluster size is derived from `FreeMem` at mount time** — a parameter,
   not a code path. 8 KB clusters on a Plus, 512 bytes on a G3.

## 9. First write to a cluster promotes it (parked)

**First write to a cluster promotes it:** read it from the base image,
   copy it into the shadow, then apply the write. Once per cluster.

## 10. The shadow fingerprints its base (parked)

**Shadow header carries a fingerprint of the base** (size,
modification date, checksum of a few sampled blocks — not a full CRC
on a 68000). Refuse to merge if the base has changed.

## 11. Merging is resumable (parked)

**Merging is resumable.** Mark each cluster as merged as you go; a
crash mid-merge resumes where it stopped. A half-merged image is the
worst possible state. Offer merge-to-a-copy as a variant.

*Decisions 6–11 and 32 describe something not in the running program:
it was built, measured on real hardware, and parked (decision 36).
They are kept whole because they are what it does when it comes back.*

## 12. Divergence disables features; never two implementations of a function

**Divergence between platforms means disabling features, not
duplicating implementations.** A feature absent on the Plus is a code
path that never needs testing on the Plus. Two implementations of one
function means two paths to test everywhere, and bugs live in the
seam. Read-ahead cache size, simultaneous mounts, background checksum
verification, decompression: all *additions*, gated by capability.

*Amended by the maintainer, 2026-12-05: a hot loop may be written in
68000 assembly beside its C.* The 68000 runs the assembly; every other
machine, and the host tests, run the C, which stays the reference. It is
allowed only where `ci.sh` runs the assembly under qemu-m68k against the
C over a real corpus and requires the same bytes (`make moofsame`, every
track of every MOOF in `fixtures/real`), so the seam is tested on every
commit rather than trusted. Ruled on the first one, the GCR data field
(`src/mm_moof_68k.S`): 0.68 s a track to 0.38 s, and smaller.

*Amended by the maintainer, 2026-12-14: the driver will be rewritten
wholly in 68000 assembly, once the file-server work (53) is settled.*
The reason is the system heap: `.MacMount` is resident there, and on a
System 6 machine with AppleShare logged in and Apple's 128 KB boot heap
it was measured about 3 KB short (`VERIFIED.md` § `An image mounted off an AppleShare volume, on a real Plus under System 6.0.8 (2026-12-13)`). Until then the C driver
stands and bench floppies carry a larger boot heap. The rewrite ends
with one full test batch across the tiers. Not yet settled, and to be
ruled with the rewrite: whether the driver's shared core C
(`mm_map_locate`, `mm_transfer_read`) stays the host-tested reference
with the assembly checked against it in `ci.sh`, as for the hot loop.

## 13. Probe capabilities, never version numbers

**Probe capabilities, never test OS version numbers.** Emulators and
patched systems lie about versions. Ask "does an external file
system attach?", "does the async call return?", and fall back to the
canonical path.

## 14. One path now; the panel no longer displays it (amended 2026-12-01, 2026-12-20)

**Keep the System 6 path live everywhere**, behind a setting. Forcing
the slow path on a G3 is a free A/B when a mount fails. Display the
selected path in the interface — it is both the user's diagnostic and
our bug-report channel.
*Amended by the maintainer, 2026-12-01: there is one path now, so a
line naming it could never read differently, and the panel no longer
shows it. MMProbe reports the map the driver reads by; the line comes
back if a second path ever does.*

*Amended, ruled by the maintainer 2026-12-20: reads stay asynchronous
below Prime, and are waited for at interrupt level 0 so the File Manager
sees a completed read.* Prime issues the host read asynchronously as
before; entered at IPL 0, and not from inside our own completion's call
into IODone, it then waits with interrupts enabled until the whole
request is done, and the completion only records each step's result.
Entered at a raised IPL, or from inside that completion, it returns in
progress as it always did. Why: the System 7.5.3 Finder abandons an
asynchronous `_Read` whose parameter block is on its stack when the read
does not complete inside the call, and the File Manager then stops the
machine at interrupt time (`VERIFIED.md` § `A Finder copy out of a late-completing volume freezes 7.5.3 (emulated, 2026-12-19)`); every file server's
read, and any host driver that defers, completes late. One path still:
the same issue, pump and completion serve both, and the interrupt level
only decides whether Prime stays for the answer (decision 23). Measured
cost: `.MacMount` 8414 → 8518 bytes, and the log ring 1920 → 1792 bytes
to keep eight mounts at the floor (that trim ruled by the maintainer,
2026-12-20, over six mounts there). Risks: a caller of a read at IPL 0
now waits for a server that has gone until the transport gives up
(AppleTalk about two minutes, measured; TCP when the connection closes);
a read started at IPL 0 from inside another driver's deferred task would
wait for a completion that cannot run until that task ends, which the
`inIODone` test covers only for our own completion. `VERIFIED.md` §
`Prime waits at interrupt level 0 (decision 14, 2026-12-20)`.

## 15. Displayed volume names are not identifiers

**Volume names will be truncated, so handle it explicitly.** An ISO
9660 volume identifier is 32 bytes; an HFS volume name is 27
characters. Mounting can therefore shorten the displayed name, and two
distinct images can display the same one. Never treat the displayed
name as an identifier, and show the full name alongside the truncated
one.

## 16. Present the volume as ejectable

**Present the volume as ejectable**, so dragging it to the Trash and
"Put Away" unmount it with no untrue alert and no drive queue entry
left behind — the way MountImage behaved. Both are measured to do
that. The Finder's `Eject Disk` and Command-E differ by system: on
Systems 6 and 7 they put the volume straight back (harmless; the
driver posts one diskEvt), on Mac OS 8 and 9 the Finder unmounts. The
panel's Unmount stays. What had made this hard was that from outside
MacMount there was no clean unmount: with `diskInPlace = 8` the Trash
raised a sentence untrue of a virtual volume. The byte that produces
the behaviour is in decision 27. Ruled 2026-12-11 (Eject stays a
put-back below Mac OS 8: no unmount from inside the driver, no INIT)
and 2026-12-12 (merged), after the LC475 (7.6.1) and SE/30 (6.0.8)
bench runs; `VERIFIED.md`, "Apple's answer in our driver, the third
ejectable variant, on six tiers (2026-12-11)".

## 17. Writing matters most for floppies

**Writing matters far more for floppy images than for CD images.**
Nobody edits a CD; everybody wants to save into an 800K image. A
shadow file for a 1.4 MB image costs nothing, so shadow mode is the
default whenever a writable image is mounted — protection without
giving up the capability. *Still the reason writing is worth bringing
back, and the reason a floppy image should prove it when it is.*

## 18. Eject unmounts and removes the drive queue entry (narrowed by 33)

**Eject and unmount are not the same thing, and conflating them
strands the user.** Ejecting a real floppy leaves the volume offline:
dimmed icon, and the system demands the disk back on the next access.
That state is meaningless for a virtual volume and there is no way out
of it. On an eject control call, genuinely unmount and remove the
drive queue entry. If a file on the volume is still open the unmount
fails with `fBsyErr`; report that explicitly rather than
half-tearing-down. *Narrowed by decision 33: the driver does the
teardown, but it may not call `PBUnmountVol` itself.*

## 19. An incomplete capture refuses by name, never truncates

**A capture that cannot be complete must refuse by name, never
truncate.** MountImage 1.2ß2 shipped the other choice: it took the
three extents a file control block holds, kept computing addresses
past them, and read and wrote blocks belonging to other files. The
failure is not that it stopped early — a partial map still mounts and
still looks like a working volume. Three things prevent it here and
all three stay: `mm_hfs_file_extents` compares what the descriptors
cover against the file's real length; `mm_map_locate` returns
`kMMErrRange` past the last extent rather than extrapolating; the
driver takes the volume size from the map, so a short map is a short
volume. Any new capture path needs its own version of that check.

## 20. Change the map's unit; never add a structure beside it

**When the map cannot express a real layout, change the map's unit —
do not add a structure beside it.** A fragmented Disk Copy 4.2 image
needs one 512-byte volume block to have two device offsets, which a
block-indexed extent cannot say. The cheap fix was a seam table
alongside the extent array; it was rejected because "the driver knows
nothing else" is the contract, and a second structure consulted in the
hot path is exactly where bugs live. Addressing the volume in bytes
cost a rename and made `mm_map_locate` *shorter*. Prefer that shape of
fix.

*Where the seams fall.* Disk Copy 4.2's 84-byte header puts every run
boundary of a fragmented image inside a 512-byte block, and a run
boundary meets a 2352-byte CD sector only once every 147 allocation
blocks, which is what `sectorSkew` is for.

## 21. When the OS will not answer, read the disk through the driver's path

**When the OS will not answer a question, read the on-disk structure
through the path the driver already uses.** Nothing returns a file's
fourth extent (a file control block holds three; a stock System 6
volume copies an 800K image into four runs); the rest are in the extents
overflow B-tree, and the
File Manager will not open that file. It is read through the host
disk's own driver at composed device offsets — the mechanism every
other read here goes through — rather than by inventing a File Manager
trick or a second I/O path. It terminates because the extents file's
own extents always fit in three descriptors, which is an HFS invariant
and not a hope.

## 22. Every walked record is checked against what it continues

**Every record taken from a structure we walk is checked against what
it must continue.** A B-tree descent that lands in the wrong subtree
returns another file's extents — the MountImage failure arriving by a
new route. `mm_hfs_overflow_extents` requires each record to begin at
the allocation block the fork left off at, so a mistaken descent
yields `kMMErrCorrupt` and never a plausible map. Make wrong answers
impossible rather than unlikely; that is what makes a result
trustworthy without reading the file back to confirm it.

## 23. A data property may branch a function, not fork it

**A property of the data may branch one function; it may not fork into
two implementations.** Flat extents (the payload is the whole sector)
and structured ones (sync, header and ECC between payloads) take
different paths inside `mm_map_locate`, `mm_map_validate` and
`mm_compose_map`. That is one function asking one question about its
input, not the duplication decision 12 forbids. The test is whether a
new format has to be written twice. It does not.

## 24. Verify the case, not the average

**Verification must target the case, not the average.** The probe
compared 62 blocks sampled across 1600 and reported success — while
missing all six blocks that straddle a seam, which were the only
blocks the work had changed. When a capability is added, derive the
inputs that exercise it *from the data* and check every one. A green
result that could not have gone red is not a result.

## 25. A remedy failing with the problem is a fallback, not the fix

**A remedy whose failure mode correlates with the problem is a
fallback, never the fix.** Copying a fragmented image into a
contiguous file via `PBAllocContig` looks like it solves fragmentation.
It needs a contiguous free run the size of the whole image, which the
volume that fragmented the file often has not got. Build the thing
that always works first; keep the copy as a named fallback whose
precondition is shown to the user rather than discovered by them. *The
copy itself is out of scope — `OPEN_ITEMS.md` part 1 — because the
thing that always works was built.*

## 27. The byte is measured — diskInPlace is 2, and an eject keeps the disk in

**A decision names a behaviour; the byte that produces it may say the
opposite, and only the machine knows which.** Decision 16 asked for
ejectable; the byte that produced it on a System 6 Finder was
`diskInPlace = 8`, *non-ejectable*. So the behaviour is the decision,
the value is an implementation detail to be measured, and **the
measurement goes next to the value** — or the next reader sees the
number, reads it as a violation of decision 16, and changes it.

**What ships is 2**, and the drive-queue lifecycle around it is
unchanged: `drvr_mount` enqueues with `diskInPlace = 0` and no size and
fills both in afterwards, and `drvr_unmount` empties the entry before
it dequeues it.

**2 failed twice as it was first spent**: an eject unmounting from
inside Control (decision 33's deadlock, which froze a 6.0.8 Plus) and an
eject taking the medium out (decision 18's offline volume, which hung a
real 7.6.1 at `Eject Disk`). **The third answer, Apple's own image
drivers', is what ships**: an eject that finds the volume offline posts
one diskEvt to put it back; online, it does nothing; with no volume, it
tears down at once; and accRun tears down once the Finder has unmounted.
The panel's own post-mount diskEvt makes 4.1 and 6.0.8's MultiFinder
eject a fresh mount, and the driver puts it back. `VERIFIED.md`,
"Apple's answer in our driver, the third ejectable variant, on six tiers
(2026-12-11)".

**The cost is a floor fact** (decision 34): the driver is 7838 bytes,
and at the 4.1, 512 KB floor it gets five mount slots with about 0 bytes
of headroom — the fifth is lost between 7838 and 7862. Any driver growth
needs a floor run first.

## 28. The panel remembers nothing it displays (narrowed by 41)

**The control panel remembers nothing; it asks the machine.** A cdev
is a code resource thrown away between visits, so there is nowhere to
keep anything even if it were wise — and it is not, because the state
can change without it: the user drags the volume to the Trash and the
Finder unmounts it without telling anybody. Everything the panel
displays is derived, on the spot, from the drive queue and the VCB
queue. That also means "mounted" is decided by there being a *volume*,
never by there being a drive queue entry; the two come apart, and a
panel that read the drive queue alone would offer to unmount something
already gone. The same rule is why the driver has to be detached from
the panel's resource file, and why the write choice cannot be sticky.
*Narrowed by decision 41: the panel inherits the list of images that
have been LOADED, because nothing on the machine holds those. What it
inherits is a location and an identity — never a description, never a
mount status. What is DISPLAYED is still derived, on the spot.*

## 29. CLAUDE.md and DECISIONS.md change with the model, in the same commit; neither tracks state

**When the model changes, `CLAUDE.md` and this file change in the same
commit.** The `VExtent` is printed in `CLAUDE.md` and every session is told to build
against it. A stale comment gets ignored; a stale instruction sheet
gets *obeyed* — the next session resolves a disagreement in that
file's favour and writes the old model back. `tools/check_docs.py`
catches a renamed path, not a wrong idea.

**Nothing else in `CLAUDE.md` or here is allowed to track state**, for the same
reason. `CLAUDE.md` is loaded in full at the start of every session, so
it carries the rules and a pointer to the Contents, and the reasoning
lives here. The run that measured a decision, the hypothesis
that was wrong on the way, and the milestone that built it belong in
`VERIFIED.md`, `MACOS-NOTES.md` and `PROGRESS.md`.

## 30. The user picks the cue sheet; the sheet names its image

**A sidecar is never looked for. The user picks the cue sheet, and the
sheet names its image.** The direction is the whole decision. Going
the other way — the user picks a `.bin` and we hunt for `Disc.cue`
beside it — means deriving one file's name from another's, which is
what "detection is by content, never by extension" forbids; it was
built and taken back out for exactly that reason. What replaced it has
no guessing in it: a picked file that reads as cue text is a sheet (by
content, `mm_cue_looks_like`), the sheet says which file holds the
track worth mounting, and `mm_mac_capture` opens *that*.

## 30a. A derived sibling sheet is a candidate, checked, never believed

**And one look the other way, which narrows 30 rather than reversing
it.** `sibling_sheet` in `mac/mm_mac.c` derives `Disc.cue` from a
picked `Disc.bin` and tries it, because otherwise a mixed-mode disc
mounts as its first track with no idea where that track stops.

**What makes the guess safe is that it is never believed.** The
sibling has to open, read as cue text by content, parse, have a data
track — and that track's `FILE` has to name *the very file the user
picked*. What it then claims still goes through `mm_detect_cue`
against the bytes. So the worst a wrong guess can do is nothing, and
the distinction 30 is really drawing is **guessing versus checking**:
deriving a name finds a *candidate*, it does not decide anything. The
direction still matters where no check is available — a `.ccd` cannot
name its image, so nothing derives one for it.

Two things follow. The check that matters is the **size**, because a
sheet whose track starts in the right place and stops early passes
everything else and produces a volume that is quietly short — decision
19 arriving through a text file, and `MMImageInfo.fsBytes` refuses it.
And **a candidate that has passed stops being a candidate:** the row
keeps the *sheet*, not the image. Keeping the image and re-deriving
the name every visit is what let a row go on validating after its
sheet was deleted, then mount the image alone.

## 31. Present what a Macintosh CD drive would have

**Present what a Macintosh CD drive would have presented, and nothing
more.** The rule the other presentation decisions turn out to be
instances of. A multisession disc shows its **last** session, because
that is the table of contents a multisession-capable drive reads — so
there is no session to choose and no panel to choose it on. A hybrid
disc shows the HFS volume, which is what a *Macintosh* would mount.
Audio tracks are counted and described and never presented, and a
mixed-mode disc's volume ends where its audio begins.

*And an AUDIO DISC is what that rule looks like from the other
side.* A disc with no data track on it has no volume and never had
one — so what a Macintosh CD drive presented was **the drive**: a
table of contents, answered through `_Control` csCode 100, and
Apple's `Audio CD Access` in front of it inventing a volume of
empty `'trak'` files. So MacMount presents the drive and the table
and stops there. It still presents no track: there is no AIFF, no
sample of anybody's audio goes through this program, and the
division is Apple's own — a translator makes the files, a driver
answers what is on the disc. `mm_cue_toc` compiles the table out of
a cue sheet, which is the only thing that can say.

*And "shows the HFS volume" means one we can PRESENT.* Apple's
Firmware Restoration CD is an `Apple_HFS` partition holding an HFS
**Plus** volume, on a disc whose ISO 9660 describes every block of
it: narrowing to the partition because the map says `Apple_HFS`
hands back a window with nothing in it and throws away the only
volume anything could mount — and a Macintosh of the target era
could not read that partition either. So the partition is probed
where it would begin, through the map we already have, before the
map is narrowed: choose it when it holds something we can present,
or when the whole disc holds nothing either. Decision 30a's shape
again — the type is a candidate, and what settles it is a check the
wrong answer fails.

It has teeth. A later session's directory references files written in
earlier sessions **by absolute disc address**, so presenting the last
session means the volume still begins at sector 0 and only the
descriptor lookup moves to that session's sector 16. Take the session
as a window and the result lists correctly and reads garbage out of
the older files — decision 19 by yet another route.

## 32. The shadow is the volume's size, preallocated, contiguous if possible (parked)

**The shadow is preallocated; it is not necessarily contiguous, and it
is the size of the volume rather than of the file.** The driver
addresses volume bytes and nothing else, so "virtual block N lives at
block N of the shadow" can only mean the volume's block N; a
file-indexed shadow would need the container's map as well as the
host's, on the write path, in driver context. So the shadow holds a
raw image of the volume whatever the container was — which also makes
merge-to-a-copy produce a raw image, a feature rather than a
compromise.

*The contiguity* was there so the shadow would need no map. It needs
one anyway, since the driver may not ask the File Manager where a
file's bytes are. And insisting on it means refusing to write to an
image on a fragmented volume — where the image is fragmented too, so
the remedy fails in the same conditions as the problem, which is
decision 25 one layer up. So `PBAllocContig` first, an ordinary
`PBAllocate` after it.

**What decision 7 was actually buying is the preallocation**, and that
is kept without exception: nothing grows while a write is being
serviced. One thing follows and is not optional: **the panel says,
before the user writes anything, that changes go to a shadow and are
discarded on unmount** — moot while decision 35 stands, and it comes
back with the checkbox rather than after it.

## 33. The caller unmounts; the driver tears down; nothing calls back into the driver

**The teardown is the driver's; the unmount that precedes it is the
caller's.** Decision 18 put the whole teardown in the eject control
call so that the Trash and the button do the same thing, and that
stands. What could not stand is the driver calling `PBUnmountVol` on
its own volume: on a read-only volume nothing is dirty and it works,
and it did for four milestones; on a writable one the File Manager
writes the master directory block, which is a Prime request to a
driver that is inside a Control call, and the two wait for each other
for ever.

So whoever asks for the unmount does it in application context first,
and the eject that follows finds no volume and removes the drive queue
entry. That is what the Finder already produces, which is why the
driver's eject has always treated `nsvErr` as the ordinary case. The
general rule underneath: a driver's Prime, Control and Status share
one queue, so anything a driver calls that comes back round to itself
is a deadlock and not a slow path.

## 34. The floor is a budget; resident growth gets a floor run first

**The floor target is a budget, and a new feature spends it.** The
write path cost about eight kilobytes across the driver, the mac layer
and the panel — and on a System 6 machine that is *system heap*, fixed
at boot and not growing with RAM. `.MacMount` stopped installing at
1 MB with the Finder resident, and the panel said
`memFullErr` with no driver behind it. Constants paid for it, and the
choice of which is the decision: `MM_MAX_EXTENTS`,
`MM_DRVR_BOUNCE_BYTES` and a presence bitmap were all cut, read-ahead
giving first because giving costs speed and nothing else. Two
structures the panel kept for the life of a mount turned out to be
scratch and moved to the stack, which is the first thing to look for —
though see decision 42 for where the stack is not free either.

**The rule: anything that grows a resident structure gets a run at the
floor before it is believed.** It fails intermittently before it fails
reliably, because it is heap fragmentation as much as exhaustion.

*Which machine that is has moved down, and the rule has not.* The
measurements above were taken at 1 MB under System 6.0.8, which was
the floor when they were made and is the primary target now; the
floor is 512 KB under System 4.1. Where the two disagree the smaller
one is the floor, and a run at 1 MB is no longer the run this rule
asks for.

## 35. Read-only status is the image file's locked bit; a mount locks it, and only our own lock is cleared

**The read-only status is the image file's own locked bit, and the
file is locked for exactly as long as its volume is up.** Decisions 1
and 3 described a preference the panel held for the length of a mount.
What replaced it is smaller and harder to get wrong: there is no
preference. The checkbox shows bit 0 of the image file's `ioFlAttrib`
— the bit Get Info shows — read off the file rather than remembered.
One fact in one place: two mechanisms that could disagree became one
that cannot.

*Ruled by the maintainer, 2026-12-12: lock at mount, unlock at
unmount, and only what MacMount locked.* Loading reads the file and
changes nothing. Mount locks a file that is not locked and records, in
the driver's loaded list beside the row (decision 41), that MacMount
set it. The panel's Unmount clears the bit only when that record says
so; a lock the user set stays. A volume put away by the Trash, Put
Away or an eject, with no panel involved, is unlocked at the next
panel visit, when the row is found no longer mounted. A file on a
volume that takes no change (a locked disk, a CD) is not tried. Every
lock and unlock also moves the modification date of the folder that
holds the file, so a System 6 Finder, which acts on the bit it read
when it listed the folder, reads it again. What
it replaced — loading locked, nothing ever unlocked — left every image
ever loaded locked to every other program, with Get Info the only way
back; its reason, that a panel cannot tell its own lock from the
user's, is answered by the record.

*The record is one bit*, the top bit of the entry's name length byte:
a Str63's length never reaches 64, so it costs the driver no code and
its block no byte, and the floor has room for neither (decision 34).
It lives exactly as long as the session. **The known residue:** a
restart or a crash while a volume is mounted loses it, and that file
stays locked; Get Info undoes it. The panel re-reads the bit rather
than caching it — on load, at mount and unmount, and on activation,
the last because being brought to the front is when the user may have
come back from Get Info.

*The panel does not offer to change it*, which is `MM_WRITE_IMPLEMENTED`
being 0 in `mac/mm_cdev.c`. Every mount this build makes is read-only.
`do_mount` still asks the question it will always ask, so the line
that allows writing is written the way it will stay and is simply
never true. *This does not make decision 5 sticky:* the bit is not the
write choice, it is a property of the file that the write choice
consults.

*And the limit, said once so it is not rediscovered as a bug.*
`fLock` is a File Manager convention and stops nothing MacMount does:
our writes reach the host disk's own driver at composed device
offsets, where nothing consults it. It is what other software sees,
and what the user sees. The gate on our own writes is
`MMDevice.writeBlocks` and the constant above, and it always was.

## 36. Unreachable code costs system heap; writing's wiring is out

**Code for a capability nobody can reach is not free, and the thing it
costs is the floor.** Decision 35 turned writing off at the panel. The
machinery stayed, and that looked like the careful choice — it was
built, measured on real hardware, and deleting working code to save
nothing is vandalism. It was not saving nothing: `MMDriver` is one
allocation out of a System 6 system heap, made at Open and never
grown, so every field in it is spent whether or not any path reaches
it, and a `DRVR` is loaded into that same heap, so its code is spent
the same way. **Here, unlike almost anywhere else, unreachable code is
not free either.** Removing the wiring returned 3280 bytes, of which
1344 went straight back out on capability — `MM_MAX_EXTENTS` 48 → 64
and `MM_DRVR_BOUNCE_BYTES` 1024 → 2048, decision 34's trade run in
reverse, and the extent count is the half a user can feel because it
decides whether a fragmented image is refused.

*Parked, not deleted, and the difference is which half was kept.*
`src/mm_shadow.c`, `src/mm_merge.c` and their tests are untouched and
still pass; that is the logic, the expensive half to rebuild. What
went is the wiring, which is the cheap half and the half that rots.
`PARKED.md` §2.4 lists what to reconnect, and `panel.py --write`
and `probe.py --write` now refuse rather than mislead.

The rule this leaves is decision 34's pointed the other way: anything
that *shrinks* a resident structure gets a run at the floor too — not
because it might fail, but because the room it gives back is the whole
reason for doing it, and an unmeasured saving is a guess.

## 37. Read the catalog from disk, found by CNID, when FCBs are gone

**When the structure you were reading stops existing, the disk still
has it — and when the lookup needs a comparison you cannot reproduce,
look it up by something exact instead.**

*The first half is decision 21 again.* A file's first three extent
descriptors came out of the File Manager's file control block array,
which is what every disk mounter of the period did. `FSFCBLen` is 4 on
Mac OS 9.2.2 and 94 on System 6.0.8 through Mac OS 8.1, so on Mac OS 9
there is nothing in memory left to ask. What it was refusing for want
of is on the disk: the catalog record the FCB was copied *from*, read
through the host disk's own driver at composed device offsets, exactly
as the extents overflow tree already was. `FSFCBLen` chooses the
route, and nothing else does — asking the machine, not testing a
version.

*The second half is how the record is found.* A catalog key is a
parent directory ID and a name ordered by a case-folding table, and a
descent that reproduces that table imperfectly lands in a plausible
wrong subtree and returns another file's extents. It is avoidable
entirely: the file's CNID is in hand from `PBGetFCBInfo`, it is unique
on the volume, and the leaves are a linked list, so the walk compares
numbers and never a key. **A comparison that cannot be got wrong beats
a faster one that can**, at a read per leaf rather than one per level,
once, at mount time, in application context. The record is then
checked against what the File Manager said — CNID and data-fork length
both come from `PBGetFCBInfo` — so a record with the wrong length is
`kMMErrCorrupt`, never a map.

*One thing came free, and it closed a hole open since the first
mount.* The catalog is found through the host volume's master
directory block, which nothing here read before — and that block is
also what says `volStartBlock = 0` is true, which had been an
assumption with a comment on it. Block 2 of the drive is now read and
required to be *this volume's* MDB, agreeing with the VCB about
allocation block size, start and count. It cannot agree if the two
block zeros are different places. *The same walk answers a second question
since 2026-12-12:* which folder holds a loaded image that moved while
nothing held it open (decision 41), by the record's key rather than its
data, the File Manager then asked to confirm. *An HFS+ host volume was refused by
name here, and that guard is what made decision 38 safe to add: without
it, lifting the FCB guard would read an HFS-shaped VCB the HFS+ File
Manager fakes and compose a map naming somebody else's blocks.*

## 38. HFS+ as host everywhere; inside an image only where the File Manager reads it

**HFS+ is in scope as a HOST volume, and inside an image only where
the File Manager reads it.** This reverses "do not add HFS+ support",
which stood from the first commit, in two steps. The volume the image
FILE sits on may be Mac OS Extended, everywhere. The volume INSIDE an
image is presented as HFS+ only on a machine whose File Manager says
it reads one — `gestaltFSSupportsHFSPlusVols`, asked of the machine
and never inferred from a version (decision 13), and carried into
detection as `MMDetectWork.hfsPlus` — and refused by name everywhere
else, "Mac OS Extended needs Mac OS 8.1 or later" (at Mount rather
than at load since decision 55). The File Manager
mounts it; nothing of ours reads its catalog, so the second step cost
a volume-header check and no file system. *Asked for at the LC475,
with Apple's Firmware Restoration CD: on Mac OS 8.1 and later its
`Apple_HFS` partition is what a real drive showed, and decision 31's
probe chooses it there.*

*What forced it is where Mac OS 9 keeps things.* Drive Setup
initialises a disk as Mac OS Extended when nobody stops it, so a real
Mac OS 9 machine's images are on HFS+ and MacMount refused every one
of them by name. The refusal was correct and it was not a mount. The
alternative on offer — tell the user to keep a Mac OS Standard
partition for images — is not using MacMount, it is working around it.

*Why it cost far less than the old rule assumed.* The fear was a
second catalog ordered by a Unicode case-folding table nobody wants to
reproduce, and decision 37 had already removed it: a record is found
**by file number** along the leaf chain, so nothing compares a name.
What was left is a volume header, a record layout, eight descriptors
instead of three, and a two-byte key length. Both file systems reduce
to the same three facts — geometry, catalog fork, extents fork — so
the capture is written once and only the record parser differs, and
`src/mm_btree.c` carries the five numbers the two trees differ in as
one layout constant (decision 23). What is refused is a file in more
runs than `MM_MAX_EXTENTS`, on either host file system, which is
decision 19 and not an HFS+ limit.

*The one place it costs.* An HFS+ catalog uses four-kilobyte nodes
where every HFS tree here uses 512. That buffer is not kept in the
panel's storage: the panel asks for it with `NewPtr` **only after
meeting such a volume** and frees it when the capture is over, so the
floor — a machine whose File Manager cannot mount HFS+ at all — pays
nothing. Decision 34 obeyed by making the cost conditional rather than
by refusing the feature.

*And the limit that keeps the old rule's point alive.* An HFS+ path
can never run on the floor target, so it is the first thing here the
primary machine cannot check. What stands in for it is a disk **Drive
Setup wrote and the Finder copied a file onto**, walked on the host by
the same C functions (`tests/unit_hfsplus_real.c`). Synthetic nodes
prove the parser agrees with us; that disk is what says we agree with
Apple.

## 39. Look for known things only behind a check the wrong thing fails

**When the program knows exactly what it is looking for, it looks —
and what makes that safe is a check the wrong thing cannot pass.** The
Install button used to name three files and a disk and hand the user
to Standard File to go and find them: a hunt through somebody else's
folder structure, for files they have never heard of, to satisfy a
program holding the exact names. So it walks the mounted volumes
itself, and anything inserted while its box is up.

*The check is the decision, not the walking.* A folder is taken only
if it holds **all three** names. One of them alone is not evidence,
and requiring the set is something the wrong folder cannot pass —
decision 30a's shape arriving somewhere new. The consequence is the
good one: the search can *miss*, and missing lands the user in front
of the box with **Choose…** under the pointer, exactly where the old
button left them. It cannot install out of the wrong folder. So the
manual route stays and is not a vestige: it answers a copy deeper than
the walk goes or on a volume past the twelfth, and it is the only path
that reaches Standard File.

*And the disk-name list is retracted with it.* It existed to tell a
user what to hunt for, nothing hunts any more, and a catalogue keyed
on nothing is a document to keep true for no reader. One name stays as
an example for the user who has no copy mounted at all — and it must
never become a table keyed on the system version, since which disk
somebody has does not follow from what they are running.

## 40. The panel is a list; mount capacity is asked of the machine (ceiling 8 mounts, 24 rows)

**The panel is a list, and how many of its images may be mounted at
once is the machine's answer rather than ours.**

*The list.* One row per loaded image — a small floppy, the name, and
what the image is — and the controls under it act on whichever row is
**selected**: Unload, Mount (retitled Unmount), and the tick box
showing that image's locked bit. Five rows are visible; the sixth
image brings the scroll bar to life. Unload is grey while the selected
image's volume is up, because the open image file is what stops the
image being deleted out from under a mounted volume. Selection
replaced per-row buttons, which could not be aimed at the wrong image
but cost 70 pixels of width and 40 of height per row; the one failure
selection has that a button has not is a click aimed at something the
user cannot see, so `refresh` scrolls the selection into view before
it draws. The index is **not** the state decision 28 forbids: it is
validated against the list on every refresh, because a volume dragged
to the Trash takes its row with it.

*A row is not a capture, and that is what makes a dozen of them
affordable.* An `MMCapture` carries a whole `MMExtentMap` and is the
better part of two kilobytes. So a row keeps only where the file is —
about 150 bytes, and 76 in the driver's block — and **Mount captures
again**. That is cheaper and it is also righter: the file may have
moved, been replaced or been made unreadable since it was loaded.

*How many rows is a separate question from how many mounts, and the
list must never be the smaller.* A row costs less than a mount slot
(76 bytes against 86; a twentieth until the mounts stopped each holding
a whole map, a third until one request's state left the slot) — so the number is chosen for SWAPPING — every image already in
the list is a Standard File visit the user does not make, which
matters most on the machine that mounts fewest. `MM_DRVR_MAX_LOADED`
is 12 against a `MM_DRVR_MAX_MOUNTS` of 4; when six bounded four it
was an accident nobody had chosen.

*The capacity is asked for, once, and never assumed.* A mounted volume
costs the system heap far more than the driver's own slot, because the
File Manager's control blocks and buffers come out of the same fixed
heap and it does not check every allocation it makes. So `.MacMount`
takes a mount slot at Open only if the heap will still give up
`MM_DRVR_HEAP_RESERVE` afterwards — an allocation asked for and handed
straight back — and a mount past what it took is refused with
`fBsyErr`, in **one message with no number in it**: the capacity
varies with the machine and with what has been asked of it, so the
message reporting it must not state it, and there is not to be a
second.

*And the machine's answer can be ASKED FOR, which is where this
decision turned out to be half of one.* The System 6 system heap is
fixed at boot, so what the floor affords was settled before the panel
ran — and the Start Manager grows it for any file carrying a `sysz`,
including a `cdev`. So `mac/mm_cdev.r` carries one, and since decision 57 an `INIT` that
takes what it asks for. Asking the machine stands;
what changed is that we no longer take the machine as we find it.

*What caps the floor is the ALLOCATION rather than the reserve*, which
is the shape this decision wanted: a third slot needs more contiguous
heap than the floor's largest free block, so Open comes down to two on
its own and halving the reserve changes nothing. It is why the gate is
a slot count decided at Open rather than a free-space threshold read
at mount time — the total matters as much as the largest block, and
neither predicted the failure that turned out to be a register bug.
**This is decision 12 with a number in it:** a capability gate
measurable at runtime, better than a version test and better than a
constant, because it is also right on the machine nobody has tried.

*And the CEILING is one number on every machine:* **8 mounts, 24
loaded rows** (`MM_MAX_IMAGES`), from a Macintosh Plus at the floor
to a G4, not scaled by the System and not scaled by RAM. A bigger
machine could afford more and the gate would hand it over — and
finding out how many would be a second capacity to test on every
tier, in service of a case nobody has. Eight is what the primary
target grants and feeds — System 6.0.8 at 1 MB — which makes it the
number that has been *run* rather than the number some larger machine
would tolerate; uniformity of use is the product, and that is as true
of how many volumes a user gets as of what the panel looks like. What
still varies is what a SMALL machine gets, because the gate comes
down where the block will not allocate. Asking the machine decides
how far *down* to go, never how far up.

*And the FLOOR is where it comes down, which is this paragraph's own
prediction arriving.* System 4.1 at 512 KB answers **five**, out of
the driver's own ring — `open -32 5` — where the primary target
answers eight. Half the RAM and three slots fewer, with **not one
constant changed** to get there, which is the whole of why the
capacity is asked for rather than stated. Six of them were fed at
once once — six volumes on the desktop across four geometries, one
opened and read while the other five were up.

*The number has MOVED EIGHT TIMES, and what moved it was the
driver's size rather than any decision here.* It was five; the
expansion work grew `.MacMount` and the floor answered **three**;
dropping the MacsBug names gave 700 bytes back and it answered
**six**; the host-identity guard, 164 bytes of `DRVR` spent so a
swapped disk cannot be read as the image's, took one back and it
answered **five**; the thinning of M129 and M130 took 264 bytes off the `DRVR`
and it answered **six**; a MOOF's missing sector failing with the
Sony driver's own number, 20 bytes, took one back and it answers
**five** (decision 52). On branch `afp-read`, the file-server reads
took one more (**four**, decision 53), and one request's state leaving
each slot (274 bytes a slot to 86, 246 bytes off the `DRVR`) gave the
floor **eight**. Nothing about the gate changed on any of the eight. So the figure above is what the
floor granted on the day it was last measured and not a property of
this program — which is the difference between a capacity asked for
and a capacity stated, said once here so that a future session
reading "five" treats it as a measurement to repeat rather than a
number to preserve.

*Ruled by the maintainer, 2026-12-14: at the floor the eighth volume may
meet the Finder's own "There isn't enough memory to work with another
disk."* With 86-byte slots (branch `afp-read`) System 4.1 at 512 KB grants
all eight; seven reach the desktop. The Finder's message is clear, so no
reserve is held back for the volume's own system-heap cost.

## 41. The loaded list lives in the driver: location and identity, nothing displayed

**The list of LOADED images outlives a visit, and the session is what
holds it. Nothing displayed is remembered — every row is captured
again before it is drawn.**

*What forced it is decision 40 meeting the floor.* While the panel
held one image, "ask the machine" was the whole answer. Then the panel
became a list of a dozen, most of whose rows can only ever be images
loaded and not mounted — and a loaded row holds no open file by
design, so nothing on the machine held them. Closing the panel wiped
the list, and under System 6 the panel is a desk accessory you close
to get back to work: "mount, close, use it, come back, unmount, mount
the next" is the only sequence the machine allows.

*Where it lives: the driver, because the driver is the only thing here
with a session's lifetime* — in the unit table from startup (decision 57)
until the machine restarts, exactly the lifetime this asks for and no
longer. A `cdev` has nowhere of its own, and a file would outlive the
session and be the wrong lifetime in the other direction. So loading
an image opens `.MacMount` if startup did not; a machine that will
not give the driver room simply does not remember, and the load itself
still works. The cost is a **field** in `MMDriver` rather than an
allocation made when the first image is loaded, so the block is sized
once at Open, when the heap is at its emptiest and decision 40's
reserve check already decides what the machine can afford.

*What is kept is a location and an identity, and nothing that could be
displayed:* where the file is, the volume's reference number, and the
file's catalog node ID. And one bit beside them, never displayed:
whether MacMount locked the file at mount, so a later visit clears
only its own lock (decision 35). **The identity is what makes the location
safe.** Under System 6 Standard File hands back a working directory
reference number, a table entry with a lifetime of its own, so a
location resolved a quarter of an hour ago is not promised to still
mean the same folder — and one that had come to mean somewhere else
would describe a different file in the row the user loaded, a
plausible wrong answer. The capture's `fileID` and `hostVRefNum` are
compared against the entry's, and one that fails is dropped and never
drawn. The same comparison matches a mounted volume to its row, by
number rather than by name, and `mm_mac_mount_file_ref` plus
`PBGetFCBInfo` turn the driver's own file reference number into a
whole row — so a row that came back anonymous is fixed by asking.

*The panel reaches that block DIRECTLY, and does not go through a
Control or Status call to get at it.* Prime, Control and Status share
one request queue, so a Status call reaches a driver with a read
outstanding only after that read has finished — and the panel asks
when it OPENS and on every null event, which are exactly the moments
the Finder is reading the volumes already mounted. There is nothing to
serialise against: the driver never reads the list and never writes
it. **This is state the driver hosts, not state it owns**, and
`drvr_block` in `mac/mm_mac.c` is where it lives.

*A ROW WHOSE VOLUME IS MOUNTED IS NOT CAPTURED AGAIN, and that is the
one exception.* Re-reading an image file while its own volume is being
served from it stops System 7 with an illegal instruction
(`MACOS-NOTES.md`). It was doing no work anyway: a mounted row's
identity comes from the driver handing back the reference number of
the file it is serving, which is a better answer than a re-read. So
such a row says "Mounted." until its volume goes. `describe_rows` in
`mac/mm_cdev.c` is where that choice lives, and it runs after
`reconcile` because which rows may be captured is decided by which are
mounted.

*The location follows the file while it is open, and a row whose disk
is out is not asked about.* A mounted image can be moved or renamed in
the Finder, and its open file's control block follows it; the row's
location is taken from that file before the panel closes it
(`row_relocate`), so the identity check that would have dropped the row
finds it where it now is. A row whose image's volume is EJECTED (VCB
kept, no drive) is not captured, mounted or asked for its locked bit:
any File Manager call naming that volume waits for the disk, and on
System 6 there is no way out of that wait (`MACOS-NOTES.md`). It says
which disk is out, and Unload and Unmount still work.

*A file that moved while nothing held it open is found again by its
number; one that is gone is SAID, and its row goes (ruled by the
maintainer, 2026-12-12).* Under 6.0.8's MultiFinder and on Mac OS 9
the panel's files close with the panel, so a loaded or mounted image
can be moved or deleted where no control block follows it. The row's
file number is looked for in the host volume's catalog by decision
37's walk — one reader, and no second way of asking on the Systems
that would offer one (decision 12) — and the File Manager is then asked
for that number in that folder before the row believes it. A file no
longer there, or on a volume that has gone, puts up "“name” cannot be
found." and the row is removed, its volume unmounted first if it was
up (decision 33). The box waits for a moment a box is safe — a click,
a key, the panel's activation, or Mount — and never comes from a null
event, where a modal box re-enters the cdev under System 6; until then
the row says its file cannot be found. A row that could not be asked
about (no memory, a host no disk driver serves) is still dropped
without a box.

## 42. Map-sized memory is the caller's, never the stack

**Anything map-sized is the caller's, never a stack local — and the
stack a control panel runs on is somebody else's.** Decision 34 is
this rule about the System 6 system heap, where the failure is an
allocation that returns null and a panel that says `memFullErr`. On
the stack the same overspend is silent: it writes into whatever is
below, which on the machine that found this is the Finder's own heap,
and the machine stops later, somewhere unrelated, with nothing
pointing back.

*What forced it.* Detection had two `MMExtentMap`s and a
`MMPartitionMap` as ordinary locals, and the capture around it a third
map — 5429 bytes of stack, where a control panel opening on System
7.0.1 has 3639 before the Finder's heap begins. Reopening the panel
onto one loaded image bombed the Finder seven times in eight, for
sixty milestones, and every earlier attribution was wrong: the drive
queue entry, the Trash, the second volume, the mount count, a working
directory reference number, and the sibling cue-sheet probe. The
numbers were read off the machine rather than reasoned about, by
`MM_STK_PROBE` and `MM_STK_PAINT` in `mac/mm_cdev.c`, off in every
ordinary build; the floor's figure is far larger, which is why the
primary machine was never at risk and could not have found this.

*So the working memory comes from the caller*, which is what the cdev
rule already said for `mac/` and what `MMDetectWork` now says for the
core's detection path. The panel's storage is a `NewHandleClear` in
the **application** heap, so moving it there costs the system heap
nothing.

*The general shape, because it will recur:* a structure sized by
`MM_MAX_EXTENTS` is a resident-structure decision wherever it lives,
and where it lives has to be chosen. The three places are the driver's
block (system heap, sized at Open), the caller's working memory
(application heap, per visit) and the stack (borrowed, and the
smallest of the three by an order of magnitude).

## 43. Installing is a separate program; dist/ current before a tag; one panel ships

**Installing is a SEPARATE PROGRAM, and it is not this one.** The
panel had an Install button, then a box behind it when there were
three things to install, then an application of its own, which has
left this repository. Setting a machine up is done once, by somebody
willing to quit the Finder for a minute, and mounting an image is
done every day — the period drew the same line, and Apple's
Installer was an application. What a user installs by hand is one
file, the control panel, so **"one file, one identical interface
everywhere" is intact**.

*What this repository owes a release is BYTES.* **`dist/` must be
current before a tag**, because the release publishes what is
committed there, and **one panel ships, `MacMount.bin`, the one built
with FinderDrop's System 6 drag sender**; its wrapper decodes to
`MacMount`.

*Amended by the maintainer, 2026-12-16: only the panel with dragging
ships, and it is called MacMount.* The panel without the sender is no
longer built. Until 0.8.1 two panels were published, `MacMount.bin`
patching nothing and `MacMount-dragging.bin` with the sender; from 0.9.0
the first name is the second panel. The release notes and the public
`README.md` do not mention the installer.

*The panel got smaller, and that is the measurable half.* 49670
bytes of code resource before any of this, 46652 after — every byte
of it resident in the Control Panel's own space for the length of a
visit, in service of a button most users press once. The driver is
unchanged, byte for byte: none of this was ever system heap
(`MACOS-NOTES.md` — shrinking the panel buys no mounts, shrinking
the driver does).

*What the panel keeps is the sentence, and it names NO PRODUCT* (but
PC Exchange and UDF Volume Access: 55). A
mount refused for want of a translator says which kind of File
Access extension the machine has not got — decision 3's rule, the
reason next to the thing that cannot happen. It named a product
once, and that was wrong: any external file system that reads the
format will do, so naming one tells a user who has another that they
lack something they have. **The panel does not recommend and does
not point at an installer** — that keeps the refusal true however
many translators exist.

## 44. Bytes known but absent are a fill extent, inside the map

**When the bytes are not in the file and are known anyway, the map
says so — and it says it inside an extent, never beside one.** An
uncompressed NDIF stores a disk's free space as a chunk with no bytes
in the file at all. That was the reason NDIF was refused for eighty
milestones, and the reason was right about the danger: read flat, such
a file mounts correctly up to its first gap and then hands back the
next chunk's bytes at offsets that look right — decision 19 by yet
another route, and the one format that arrived at it through a
SUCCESS rather than a refusal.

*What changed is only who the rule was protecting.* "A fill extent is
not the answer" stood while the answer was "refuse the format", and
what it forbade was pointing `fileOffset` at bytes that are not the
volume's. It did not follow that the map cannot SAY a run is zeroes,
and saying it is what the whole format cost: `mm_map_locate` gains an
out-parameter, `mm_transfer_next` fills the buffer instead of issuing
a read, and `mm_compose_map` passes such an extent through untouched,
because the host file's own runs have nothing to say about bytes it
does not hold.

*A sentinel and not a field*, which is decision 20's move again: the
unit changed rather than a structure appearing beside it.
`sectorSize` and `dataLength` of zero were already illegal, so
`VExtent` is the twenty bytes it was, `MM_MAX_EXTENTS` costs what it
cost, and the floor pays only for the code — **178 bytes of `DRVR`**,
measured, which is what decision 34 says to measure before believing.

*And what a fill extent must never become is a decoder.* The line is
still DART's — whether the volume's bytes are in the file, or are
known without being anywhere. A zero-fill chunk is known. A
compressed chunk is not, and is refused by method.

## 45. Confirm a guessed geometry far enough in that a wrong one fails

**A guessed geometry is confirmed on a structure far enough in that
the wrong geometry cannot hold it.** Decision 30a says a derived
candidate is safe when it is checked rather than believed. This is
what makes a check worth anything: it has to be something the wrong
answer fails.

*What forced it.* A 2336-byte-sector track has no signature — a
sector begins with its payload — so the two framings that name
covers are tried and confirmed by finding a volume. Confirming on a
master directory block claimed **every raw HFS floppy image in the
fixtures**: an MDB is at volume byte 1024, which is inside the first
sector of any geometry with a 2048-byte payload, so it sits at file
offset 1024 whether the sectors are 2048 bytes wide or 2336 and says
nothing about which. The test passed because it could not fail —
decision 24, arriving in a detector rather than in a probe.

The volume descriptor is sixteen blocks in, so reaching it has
crossed sixteen sector boundaries and its file offset differs by
4608 bytes between the two readings. That is the check the wrong
geometry cannot pass. **The distance is the evidence**, and a
confirmation that reads something in the first sector of a volume is
confirming that the file exists.

One thing follows and is kept: a 2336-byte track whose only volume is
HFS is **not** recognised, because nothing in such a file could
distinguish it from the flat image it looks exactly like. A format is
supported where the bytes can say so, and not where we would be
guessing.

## 46. Evidence at the end of a file is asked first

**A container may say what it is at the END of the file, and then it
is asked first.** UDIF was out of scope from the first commit for
needing chunked decompression. That is true of every `.dmg` anybody
distributes and was never true of the format: the same `hdiutil`
writes UDZO, UDRW and UDTO, and only the first needs a codec. The
line that admits it is DART's and NDIF's — whether the volume's bytes
are in the file — and decision 44 had already bought the other half,
since a `.dmg` stores a disk's free space as a chunk with no bytes in
it at all.

*What is new is where the evidence is.* The trailer is the last 512
bytes of the file, so detection asks the END of a file before it asks
the front, which nothing else here does. It has to: an uncompressed
`.dmg` **begins with the disk it holds**, so a detector reading the
front finds a raw image, mounts it, and serves the property list and
the trailer as volume bytes — decision 19 arriving through a
container that looks *right* rather than wrong. The rule generalises
past this format: where a container's evidence is not at the front,
the question is asked in the order the evidence is in, and not in the
order the file is.

*And the floor paid nothing.* The list is compiled at capture time in
application context; `--gc-sections` keeps every byte of it out of the
`DRVR`, which is unchanged but for one byte of layout. What grew is
the panel, which is not system heap (decision 43).

## 47. A segmented NDIF is a reader over the concatenation

**An image may arrive in several files, and what it costs is a
reader rather than a container.** A segmented NDIF is the same NDIF
with its data fork cut up: Apple shipped AppleShare Client 3.8 both
ways in one folder, the five segments' forks concatenated are byte
for byte its unsegmented twin's, and the two `bcem` resources differ
in a version and a flag. So the chunk table is not rewritten, its
offsets are offsets into the concatenation, and what the platform
layer hands the core is a reader over that. Detection,
`mm_ndif_parse`, the file system probe and `mm_compose_map` all run
unchanged — there is no segmented branch below detection, which is
decision 12 and the reason this cost so little. **Segments are just
more extents:** the N files' host runs, appended in segment order,
are one `MMFileExtentList` over one disk.

*Only the FIRST segment is held open, and the file control block
table is why.* It has forty entries on a stock System 6 boot disk and a
mounted image already takes four (56): a five-segment set held open would
take eight, and Apple's nineteen-segment set twenty-two of them. Nothing was lost by not holding them: the driver
never used the reference number for I/O, since it reads the host disk
at composed device offsets. **The driver is unchanged, byte for
byte.** What the other segments have instead is written down rather
than left to be found — `OPEN_ITEMS.md` part 1.

*The set is gathered out of ONE FOLDER, by an identifier and never by
a name.* `bcm#` carries sixteen bytes written identically into every
segment of one image, so a candidate is believed because it carries
them — decision 39's rule, that the program may go and look when the
check is one the wrong thing cannot pass. Names could not have done
it: Apple's own segments are `-2of5.part` in one set and
`_02of15.part` in another. One folder also makes "all on one host
volume" true by construction, which one map of device offsets
requires.

*And the census says nobody can reach it yet, which is stated so it
is not rediscovered as a defect.* All five segmented sets on Apple's
mirror are COMPRESSED, and a compressed NDIF is refused by method
whether or not it is cut up. What the work reaches today is an
uncompressed segmented image, which is one a user makes rather than
downloads — and two refusals by name that used to be wrong: a middle
segment said "Not a recognised disk image", and segment 1 offered to
have itself saved uncompressed, which would not have helped.

## 48. A volume spanning track files is joined by its sheet, then re-detected

**When ONE VOLUME is in several files, the file the user picked is
what names them — and the concatenation is checked rather than
assumed.**

*What forced it.* Every CD-i and Video CD carries one ISO 9660 volume
across all of the disc's tracks. Ripped one file per track, which is
how they are distributed, the volume fits none of its files, and
refusing it was right — decision 19, a volume that lists its
directory and reads nothing past the seam. What was wrong was what
the refusal then told the user to do: join the track files
themselves. They are a hundred megabytes each, the machine is a
Macintosh Plus, and the sheet beside them already names every one.

*What it cost is a gather, and nothing below detection.* Decision 47
had already made N files one `MMFileExtentList` and one reader over
the concatenation; this is that machinery with the set coming out of
`FILE` statements instead of a `bcm#`, and the same workspace the
panel allocates only on meeting one. `.MacMount` is unchanged, byte
for byte.

*What makes it safe is that the join is a CANDIDATE.* The files are
gathered, a stream is built over them, and detection is asked again
through it — so a volume that does not fit the concatenation is
refused exactly as the one that did not fit a track was. A set with a
file missing, a sheet belonging to another pressing, a rip whose
pregaps were dropped: each comes out short and is refused by the
check that was already there. Decision 30a's shape, which is why no
new refusal was needed for any of them.

*One guard, and it is about addressing rather than taste.* The data
track has to be the FIRST file and start at its first byte. ISO 9660
puts logical block N at disc sector N, so a spanning volume's block 0
is the disc's sector 0, which is the first byte of track 1; a window
opened anywhere else lists a directory and reads the wrong bytes. No
real rip is otherwise — the lead-in cannot be read, so nothing puts
it in a file.

*And a rip may be missing the disc's PREGAPS, which is the one thing
the bytes cannot say.* A `PREGAP` line declares sectors that are on
the disc and in no file — the opposite of an `INDEX 00`, which is a
pregap the rip kept — and ignoring it puts every sector behind it 150
too early. So it is read, the hole is counted into the concatenation,
and what describes it is decision 44's fill extent: a run of the
volume that is known and is in no file. Two things keep it honest.
The join is tried WITHOUT the holes first, so believing the sheet can
only turn a refusal into a mount. And a join made with holes has to
fit **exactly**, because a hole is the one claim here that no byte can
confirm — the bytes are the ones that are missing — so what stands in
for a check is the disc's own arithmetic: with the holes in the right
places the volume the descriptor declares is the reconstruction to the
sector, and a hole of the wrong size moves the two apart. A disc whose
volume stops short of its last track is refused by that, which is the
safe direction.

*And the sheet stays the only way in.* A lone track file is refused
by name and the name says to load the sheet. Nothing derives one
file's name from another's (decision 30), and a rip's tracks have
nothing in common to derive from: Apple's own segments are
`-2of5.part` and `_02of15.part`, and a disc's tracks are whatever the
ripper called them.

## 49. No external file system here; Foreign File Access's cost is a floor fact

**This repository carries no external file system, and the cost of
Apple's is a fact about the floor.** CD-ROM formats and MFS on Mac
OS 8 and 9 are read by somebody else's extension in front of the
File Manager; none is built, shipped or versioned with this program.

*What is kept here is that cost*, because the panel's refusal
depends on it:
**Foreign File Access ALONE** grows a System 6 machine's system heap
by 140288 bytes at startup, whether or not a disc is ever put in the
drive — about thirteen per cent of a 1 MB Macintosh, against 17614 for
MacMount — which is a RESERVATION and not a size: a `sysz` of
156672 (`MACOS-NOTES.md`). **The format modules ask for nothing**: Audio CD
Access, High Sierra File Access and ISO 9660 File Access carry no
`sysz` at all, measured in their own resource forks, and they load
into what Foreign File Access reserved. Their four forks come to
80142 bytes of code against that 140288, so the reservation is
working space and not the files. MacMount's 17614 are its driver, open from startup (decision
57); the panel's code is not system heap at all (decision 43).

*And the step that is not a copy*, for the same reason: there is one
`ToExtFS` at `$03F2`, it holds one address rather than a chain, and
the Start Manager loads extensions in catalog order — so a machine
with both boots, mounts discs and lists them perfectly using
whichever loaded last, while the other sits resident and orphaned
and **nothing on the screen says so**. Anything here that reasons about which
translator is live has to reason about that, and not about which
files are present.

*What it cost to stop carrying one:* nothing at the floor. The
driver is unchanged, byte for byte, because nothing in the driver
ever reached any of it.

## 50. The panel expands a compressed image into a file the user names

**What cannot be ADDRESSED can still be MADE, and the panel offers
that rather than describing it.** A compressed image's bytes are not
in the file until something decodes them, so no extent map can
describe one — that is decisions 19 and 44 and it does not move. What
the panel used to do about it was print a sentence: "expand it
first", "save it uncompressed". Each was true and each left the user
holding a file and an instruction.

So the panel expands it, into a file the user names. **It is asked
at load**, in a box that offers this or mounting it compressed
(decision 51) — the maintainer's ruling of 2026-11-03, which replaced
"a load only loads" of 2026-10-29. A folder of compressed images puts
up one box each, and that was accepted knowingly. The expanded file
is then loaded as an ordinary row — what lands in the list is the
image, not the archive — and mounted like any other. **Always a file
on disk**, by the same ruling: the expansion into the system heap is
gone, because a machine with that much room mounts the image
compressed instead.

*It is not the shadow.* A shadow is mount-lifetime scratch serving
WRITES into an image; an expansion is a Save As. So **decision 28 is
not engaged**, and a crash leaves a partial file the user can see.

*The code is not the panel's to hold.* The codecs and both engines
are a code resource of their own, `'MMex'` (0) in the panel's file
(`mac/mm_exmod.h`), loaded while a load asks or expands and purgeable
otherwise: a cdev's code is held whole for a visit, and under 6.0.8's
MultiFinder at 512 KB that is what Standard File has to fit beside
(`MACOS-NOTES.md`). The panel reaches it through a table the module's
entry fills, and a call that bypasses the table fails to link.
**Detection and the capture went the same way**, as `'MMcp'` (0)
(`mac/mm_capmod.h`), with the host volume's walk split out as
`'MMhs'` (0) (`mac/mm_hsmod.h`), the cue sheet, the map and the mount as
`'MMmt'` (0) (`mac/mm_mntmod.h`), and the parts run in turn by one
orchestrator (`mm_mac_capture_ops`), and so did the words a row is
described in, `'MMtx'` (0) (`mac/mm_txmod.h`). **What is resident at
once is the measure**, not any one resource's size: the panel's code
plus the modules the moment holds, plus the capture's 11 KB of
scratch, which is allocated per message rather than per visit.

*And a box re-enters the panel under System 6.* The Control Panel is
a desk accessory there, and a modal box's event loop hands it update
and null events that come straight back as messages — so a message
that arrives while another is running only draws (`mm_cdev.c`, the
entry). The end of every message frees that scratch, and an expansion
asked for from the box at load scanned freed memory until it did.

## 51. A compressed image mounts through the panel's decoder block, not the driver

**A compressed image may be MOUNTED WHERE IT IS, and what decodes it
is the panel's, not the driver's.** Apple's own self-mounting images
decode a chunk when the volume asks for a block in it; expanding the
whole disk first cost a 9.4 MB file and a minute on an LC475 where
Apple's mounted in 23 seconds. Asked for by the maintainer,
2026-11-03.

*The shape is decision 51's old one*, the volume in memory, with the
memory holding a decoder instead of a volume. At Mount the panel
allocates ONE `NewPtrSys` block (`mac/mm_dcmod.h`): the decoder's
state, a copy of the `'MMdc'` (0) code resource — `src/mm_demand.c`,
the transfer engine, `_Read` and nothing else of the Toolbox — and
one or two cache slots, each a decoded chunk. **Only the codecs the
image needs**: each is an `'MMdc'` of its own, the ID its bit, copied
in beside the cache and reached through a table in it
(`mac/mm_dcmod.h`), so an NDIF's block carries ADC alone and a DART's
one of its two methods, and only a deflate image's carries deflate's
tables. A DART block is a chunk like any other
(`src/mm_image_scan.c`), and the "best" method's tree goes in the
slot behind the block it is decoding. It fills
in where the image FILE's bytes are on the host disk and calls the
copy's entry, so every function address points into the copy. The
mount's map is the identity over the expanded volume, and
`MMDevice.readBlocks` is the block's own function with the block as
its context. **The driver knows only that**: one branch in
`drvr_setup_device`, and it parks the block in the orphan list at
unmount as it parked an expansion's memory. It allocates nothing,
calls no File Manager, and holds no codec.

*Asked of the machine (decision 13).* The block is two slots where
the system heap gives them up and one where it gives up one; where it
gives up neither — the floor always, its heap being fixed at boot —
the box at load offers only the expansion. A read is SYNCHRONOUS:
the decoder reads the host disk with `_Read` at composed offsets and
decodes before it returns, possibly at interrupt time, which is the
exposure the synchronous path always had and Apple's driver has too.
The real host drive goes with the mount, so a swapped disk is refused
rather than read as the image's, as for every mount of a file.

*What it cost the floor is nothing.* Removing the volume-in-memory
read paid for the branch: `.MacMount` came out SMALLER, and the floor
still answers six slots. `PROGRESS.md` carries the figures.

*And the ROW is the archive*, the one row in the panel whose capture
was refused. What makes it match its volume is that the mount carries
the ARCHIVE's volume reference number and file ID (decision 41's
pair), and the archive's open file goes with the mount.

## 52. A MOOF decodes per track; a missing sector stays missing; it behaves as the real floppy

**A MOOF is a floppy's tracks, decoded a track at a time by the two
routes a compressed image takes — and a sector the disk does not
have stays missing.** Asked for by the maintainer, 2026-11-26.

*What it cost is a chunk kind, not a container.* Each side of each
cylinder is an `MMChunk` of kind GCR or MFM, whose `fileBytes`
counts BITS, because a track is a loop that is not a whole number of
bytes and a sector straddling its seam decodes only if the reader
wraps at the exact bit. The scan, the expansion and the decoder
block take it as they take a DART block; the decoder is `'MMdc'`
(16), and nothing below detection learned anything else.

*What only a MOOF can say* is that a sector is not there: copy
protection wrote an address field with no data field behind it, and
every other format stores whatever bytes its tool chose. The decoder
marks each sector with the drive's answer, and **the answer is the
Sony driver's own read loop run over the track** as the ROM's source
spells it out — not a reading of what a sector "should" be: a data
mark more than 48 disk bytes behind its address is missing, a data
field naming another sector is READ, slip marks are checked, and a
sector with no address field answers with whatever error its track
leaves the driver holding, which may be its neighbour's. A mounted
MOOF's read of such a sector FAILS. An expansion cannot carry that,
so it writes zeroes, counts them, and the panel says so after it.

**A mounted image behaves as the same floppy inserted after boot** —
the maintainer's rule, 2026-11-27. So the failure carries the Sony
driver's own number: the statuses ARE the Sony driver's, nine of
them from `noNybErr` to `sectNFErr`, the only negative statuses
there are, and the driver passes a negative status through. That cost 20 bytes
of `.MacMount` and the floor's sixth mount slot, measured, and the
rule outranks the slot. **The same rule reaches the rest of a read:**
a failed one hands back what the Sony driver would have read — every
sector of the tracks before it and the good ones of the track it
failed on, in the buffer and in `ioActCount` — and a sector's tags go
where that driver puts them, `TagData` in low memory and the
separate buffer Control csCode 8 sets. Eight bytes of `.MacMount`
and four of its block, and the floor kept its five slots. No protected game yet found asks the driver
(Temple of Apshai and the Garden's others check the drive, or behave
the same either way); the rule is why, not a program. What the rule
reaches last is the drive NUMBER: a floppy-sized image (400K, 720K,
800K, 1.44M) takes drive 2 when no drive queue entry has it, one at a
time — a second takes the next number as before — because a real
floppy is drive 1 or 2, a Plus with no external drive and an LC475
queue only drive 1, and a game can behave differently from a floppy
in a third drive (`VERIFIED.md`). It is what an external floppy
would be. CD and hard-disk-sized images are unchanged.

*What the CRC is not for.* The header's CRC covers the whole file,
four megabytes read before a 1.4 MB disk could mount on a Plus;
every sector's own checksum and address field already decide what
is believed (decision 22).

## 53. An image on an AppleTalk file server is read through `.XPP` — experimental

**Experimental support, ruled by the maintainer on 2026-12-13: the driver
may read an image on an AppleShare volume with AFP reads (`afpRead`,
command 27) through the `.XPP` driver's `AFPCommand`, on AppleShare's own
session.** The File Manager is still never called in driver context (33);
`AFPCommand` is an asynchronous Device Manager call, legal there.

*Why experimental.* The session reference is not documented: it is the
word at offset 4 of the server record that the VCB extension points to at
`0xBE`. Measured identical on Mac OS 8.1 (AppleShare 3.7.4), System 6.0.8
on an SE/30 and System 6.0.8 on a Plus (`VERIFIED.md` § `AFP sessions and forks, read by hand (2026-12-13)`); its number differs per
machine (76, 76, 16), so it is read, never assumed. A client that lays it
out differently is refused by name, not guessed at (39: the record's
session must answer `afpGetSParms`). The panel and the documents call it
experimental wherever it is offered.

*Why it is not a second engine* (the maintainer left this to judgement).
Decision 23's test is whether a format has to be written twice; it does
not. The map, the formula, `mm_transfer_read`'s loop and every container
stay one; only the last step differs — where a located run of file bytes
is fetched from: the host disk's driver at an absolute address, or
`.XPP` at a fork offset. That is one function asking one question of its
mount, a branch. `CLAUDE.md`'s "no second image-access engine" names an
engine *for modern systems*; this one exists for the oldest.

*Bounds.* Over TCP (AppleShare 3.7 and later on IP) `.XPP` holds no
session, so those volumes keep the no-driver refusal until the next
paragraph is built.

*Over TCP: `.AFPTranslator`, ruled by the maintainer on 2026-12-19,
built the same day (branch `afp-tcp`).* "Local, afp, and tcp are three different types of volumes,
needing three different ways." A volume whose AFP session is TCP is read
with the same `afpRead` command sent to `.AFPTranslator` (`_Control`
csCode 240, asynchronous), its session found with that driver's `_Status`
csCode 124 at mount, its fork opened the same way. The choice is the
VOLUME's, made once at mount: an AppleTalk session stays on `.XPP` on
every system, translator or not, so this is not a newer call with an
older fallback (the rule against those holds); a TCP session has no
other way. Disk Copy 6.1.2 and 6.3.3 do the same, read from their code
(they also send AppleTalk sessions to the translator wherever Gestalt
`'afps'` bit 29 is set — the per-system choice this rule refuses). The
fetch step stays one function with one question of its mount, as above.
The volume says which it is before anything is sent: `vMServerAdr`
points to an `AF_INET` address (`MACOS-NOTES.md` § `.AFPTranslator
carries an AFP command for a TCP session`); the translator's session for
it must then answer `FPGetSrvrParms` and the fork's first bytes must be
the File Manager's (39), or the volume keeps the no-driver refusal.
A TCP mount's host stamp mixes in the session from AppleShare's record
at `VCB+0xC2` (+0x0E), which the panel believes only where it equals
csCode 124's: a reconnect builds a new VCB with the old date and drive.
Floor (34): driver 7810 to 7972 bytes, mount slot 86 unchanged (the
transport is a byte in padding), System 4.1 at 512 KB grants **8**
(`open -32 8`, 1754 free / 1186 largest after the run).

Read-only, as every mount (35). Resident growth got its floor run (34):
the AFP path cost one mount there, **5 to 4 at System 4.1, 512 KB**
(driver 7838 to 7994 bytes, mount slot 270 to 274), accepted by the
maintainer on 2026-12-13. The shrink he then asked for (2026-12-14) won
it back and more: one request's state moved out of the slots, driver
7748 bytes, slot 86, the floor **8** (`VERIFIED.md` § `An image read
through .XPP, mounted (branch afp-read, 2026-12-13)`).
*No File Manager file is kept open under a server mount.* The panel
closes its own open of the image once the volume is up; the driver's
fork keeps writers out and the row is matched by identity (41). Kept
open, that file outlives a lost connection and AppleShare 3.5 cannot
put its volume away, so it refuses every reconnect until the client
restarts; closed, it reconnects (emulated 7.5.3, `VERIFIED.md` § `The
file server on System 7.5.3, and a moved file, emulated (2026-12-18)`).
*User-facing caveat* (measured on a 1 MB Plus, 6.0.8, Finder alone): a
System 6 machine that loads AppleShare may need a larger system heap than
the boot blocks' 128 KB for `.MacMount` to open ("The driver would not
open: error -108"); 192 KB worked (`VERIFIED.md` § `An image mounted off
an AppleShare volume, on a real Plus under System 6.0.8 (2026-12-13)`).

## 54. A mounted image draws our icon: one bit everywhere, colour where Icon Services asks

**Every mount answers the Finder's Control 21/22 with our own 32×32
`ICN#` — a floppy, a disc or a hard disk drawn full size with a
dog-eared page over its corner — the floppy image included. Where Icon
Services exists (Mac OS 8.5 and later) the same three drawings answer
in colour, through Driver Gestalt.** Ruled by the maintainer on
2026-12-20, with the drawings (`tools/make_drive_icons.py`).

*The floppy used to refuse, and that was a choice of cost, not of
correctness.* An icon was carried only where the Finder's default was
wrong, and a floppy image's default — the Finder's own floppy — was
right and free. The price was Get Info: it prints the string after a
21/22 answer as "Where:", so a refusing drive read "AppleTalk" on 4.1
and 6.0.8 and "unknown drive" on 8.1. The ruling is that a mounted image
says what it is, like the others: an image of a floppy, not a floppy.

*Apple's `lgri` bytes are gone, and with them two colour pictures.*
The disc and the hard disk used to be the exact `cddr` and `hdsk`
records of Mac OS 9.2.2's `lgri` table; 8.1 matched `hdsk` and 9.2.2
matched both, and drew their own colour families instead. Our bytes
match nothing, so **8.1 draws our icon in one bit** (it has no Icon
Services to ask), and 9.2.2 draws ours in colour through the route
below. Nothing of Apple's is carried any more.

*How colour is delivered* (TN1189, "Color Icons"; how Disk Copy 6.3.3
and ShrinkWrap 3.5.1 do it): Icon Services sends Status 43 (Driver
Gestalt) with `mics` or `dics` to a driver whose `dCtlFlags` has bit 2
set, and takes a pointer to an `icns` family. The families — `ICN#`,
`icl8`, `ics#`, `ics8` each, about 4.9 KB for the three — are the
panel's resource `'MMci'`, and the panel copies them into the system
heap **only where Gestalt `'icon'` bit 4 (`HasIconServices`) is set**
(13: asked, not inferred from a version), once a boot: it asks the
driver first. Handing the block over is what sets the Driver Gestalt
flag, so a machine that never asks for colour is never asked about it,
and holds neither the block nor the flag.

*Who owns the block: nobody frees it; it lasts the boot.* Icon Services
holds what a driver answered for as long as it likes, so a block freed
while anything might still draw from it is a crash deferred; never
freeing it cannot be. The driver keeps no code to free it (34), and
knows nothing of the block but a pointer: the panel unpacks it (PackBits,
`'MMci'`), and the driver's Driver Gestalt flag, set by the handover, is
how the panel sees from the DCE that it is already there. A driver
closed and opened again would be handed a second one; that has never
been seen to happen, and it costs one block, only where Icon Services
is.

*A volume's own custom icon still wins.* An `Icon\r` file with the
volume's custom-icon bit is the volume's, and the Finder (7.x) and Icon
Services (8.5+) prefer it to any driver's; this is checked, not assumed
(`VERIFIED.md` § `Our icons on the desktop, every tier (2026-12-20)`).

*The cost is a floor fact* (34): `.MacMount` 8032 → 8414 bytes — three
records of 272 (an odd one is refused, `MACOS-NOTES.md`) where two were
542, and 76 bytes of Driver Gestalt — which cost one mount slot in
three at System 4.1, 512 KB (`open -32 8` → 7). **The log ring paid for
it, 2048 → 1920 bytes** (`MM_DRVR_LOG_BYTES`), and the floor grants 8
again; the maintainer ruled the trade on 2026-12-20 ("smaller log"),
over seven slots at the floor. Measured in `VERIFIED.md`
under the same section.

## 55. What is known to be an image loads; whether it mounts is the machine's answer

**The list takes a file known to be an image, whatever file system is on
it, and Mount is offered for every row.** Ruled by the maintainer,
2026-12-23: file system extensions were made for more formats than this
program will ever have a list of, so the line is not what is known to
mount. It was the ISO 9660 rule already (13): nobody asks whether a
translator is installed, the mount is tried, and a refusal says what could
not be accessed and what to install: PC Exchange by name for a PC's and an
Apple II's disks, UDF Volume Access for UDF, and "a CD-ROM driver" for a CD-ROM (the maintainer,
2026-12-24), the kind of extension for the rest. It never says that none is installed, since the disk may be damaged
or not one the extension takes.

*What found it out:* PC Exchange mounts FAT and ProDOS volumes from
`.MacMount` on 7.5.3 and 8.1 with nothing changed in the driver
(`VERIFIED.md`). On those two the volume keeps the icon PC Exchange gives
it, which says what kind of disk it is; on 9.2.2 it shows ours (54).

*Known to be an image* is one of three things. A container that says what
it is: a Disk Copy or DART header, an NDIF's or UDIF's block map, a disc's
sector framing, a Nero chunk chain. A partition map, Apple's or a PC's. Or
a file system recognised by name with nothing around it: FAT, ProDOS, UDF,
HFS+. **A raw file nothing in it accounts for is not one**, even at
exactly a floppy's size: detection is by content, and there is none.

*What did not move:*

- **A file cut short is refused.** A container's length is checked against
  its header, every partition but free space has to be all there, a disc
  has to reach the sector its volume is described in, and a file system's
  own size has to fit.
- **A cue sheet still has to find a volume** (`mm_detect_window`): that is
  what says the sheet belongs to the file.
- **What a Macintosh reads by itself is presented first**, so a hybrid
  disc shows what it always did (31), and an HFS+ partition is chosen over
  an ISO only where the File Manager reads it (38). A bare HFS+ volume now
  loads everywhere and is refused at Mount below 8.1.
- What is not a disk, and what has to be decoded by a codec we lack, is
  refused by name as before.

## 56. The image file is open for exactly as long as its volume is mounted

**Whichever program mounted it, and whether or not the panel is open, the
image file is open while its volume is up, and is closed, and unlocked if
the lock was ours (35), once the volume has gone.** Ruled by the
maintainer, 2026-12-23.

*Why.* The driver reads the blocks the image had at mount, by address
(33, 37). An open file cannot be deleted, so those blocks cannot be given
to another file; the lock alone is one click in Get Info. A read of
blocks that changed hands shows wrong data on the mounted volume. A write
would destroy another file, so a writable mount, if one is ever offered,
needs this first (`PARKED.md`).

*What it replaces.* The program that mounted held the file. The system
closes a program's files with the program: the panel's under 6.0.8's
MultiFinder and on 9.2.2. And a volume put in the Trash with no panel open
left its file open and locked until the next visit.

*How: the driver opens it, as the Finder's.* `accRun` finds a mount whose
file is another program's, and opens the file again while the Finder is
the current program, which never quits (`mm_file_is_finders`). Without
MultiFinder nothing closes a file but its owner, and the panel's own open
file is kept as it is. A parked file is closed at the next `accRun`,
whatever program is current.

**`accRun` is the one place the driver calls the File Manager.** The rule
against it is about a call made from inside another: the outer one waits
for the driver, the driver waits for the outer one, for ever (33).
`accRun` comes from `SystemTask`, which a program calls between its
events, and not while a request of the driver's is outstanding. The calls
name the host's volume, which none of ours can be, so none comes back.
Never a volume whose disk is out: that call stops the machine to ask for
the disk. Apple's own does the same: Disk Copy 6.2's `.HDI` leaves an
offline volume to its `accRun`, which calls `_MountVol` (read from its
code, `VERIFIED.md`).

*Accepted:*

- Between the panel closing and the Finder's next turn, the lock is all
  that protects the file (6.0.8's MultiFinder gives the Finder no time
  while the panel is in front).
- A segmented image's first file is the one held open (47); the others
  are not.

*A mount is refused when it would leave no open file for the panel.*
System 6 and earlier have a fixed table, 40 entries on the stock 4.1 and
6.0.8 disks, and a mounted image takes four: the image, the volume's two
directory files and the Desktop file the Finder keeps open. An ordinary
disk takes three. With the table full the Control Panel cannot open a
panel's file. So Mount is grey with fewer than four entries free
(`files_full`): seven images with two disks (measured), eight with one
(counted, not run). System 7
enlarges its table, and the check never bites there.

*The cost:* `.MacMount` grew by 676 bytes, which System 4.1 at 512 KB did
not have: the driver did not open (-108). **The log ring paid for it, 1792
→ 1024 bytes** (the maintainer, 2026-12-23), and the floor grants 8 slots.

## 57. The driver is opened at startup, by the panel file's own INIT

**`'INIT'` (0) in the panel's file opens `.MacMount` at startup and leaves
it open, on every Macintosh, 512 KB included** (ruled by the maintainer,
2026-12-24). It mounts nothing, shows nothing and remembers nothing.

*Why.* The driver needs about 19600 bytes of system heap to open, and on
System 6 that heap is fixed at startup. `sysz` reserves nothing: the loader
makes sure the room is free when it reaches the file, and whatever loads
later may use it (`MACOS-NOTES.md`). Opened on first use, the driver met
-108 beside MountImage, at 1 MB and at 4 MB alike. What is wanted has to be
taken when it is offered.

*The cost, measured:* 13518 bytes of application memory more than opening
on first use, on 4.1 at 512 KB and on 6.0.8 (`VERIFIED.md`).

*What was refused:* a larger `sysz` (it asks for other programs' share and
guarantees nothing); a file name that loads last (every program would want
it); a block held at startup and given back to the driver later (the heap
is as large either way and no application can use it); an exception for
512 KB (3.3% did not earn a second behaviour).

*What looks like a violation and is not:* the `INIT` says nothing when the
driver does not open. Startup goes on, and the panel opens the driver on
first use and reports the refusal, which is also what happens before the
first restart. `sysz` is 24576, what the driver takes and what mounting
takes after it.

*Its unit is asked for too.* Unit 31, or the next free one below when an
open driver holds it: `_Open` answers `noErr` with THAT driver's number.
## 58. A dropped volume is made into an image: read through its driver while mounted, one bit different

**A volume dragged onto the panel is made into a disk image; it is no
longer walked for the images on it.** Ruled by the maintainer,
2026-12-24, with every choice below. A dropped folder or file does what
it did. The walk of a file server's volume went with the walk of a disk
(53): a server's images come through Load, or by dropping its files or
folders.

*What the user meets.* A question, always, OK the default: "Would you
like to make an image of the volume “Name”?" for a locked disk, a CD or a
hard disk; for a floppy that is not locked, "The System has already used
the disk “Name”, so its dates and its desktop file may have changed. Make
an image of it anyway?". Then Standard File, suggesting the volume's
name. Then the expansion's progress window (50), with Cancel. Then the
image as a row, through `load_file`, the one door; with the list full it
is still saved, and one sentence says it was not added.

*The volume stays mounted*, because the startup disk has to be copyable.
So the copy is taken from under a File Manager that is running:
`PBFlushVol`, the drive's blocks read through its disk driver with the
File Manager nowhere in the reading, `PBFlushVol` again, and then two
witnesses asked whether the volume changed. The disk's: block 2 (for an
HFS wrapper, also the embedded HFS+ volume's header) against what it was
when the copy began. And, for an HFS or an MFS volume, the File
Manager's own record of the volume against what IT was. A difference in
either is said, "the image may be inconsistent", and the image is kept
and still offered as a row. A volume that is none of the three has
nothing that says it changed: it is copied with the machine held and
nothing is compared.

*Why the record as well* (ruled by the maintainer, 2026-12-24, on two
measurements). A flush does not bring the disk's block 2 up to date. On
6.0.8 a file created half way through a copy, flushed by nobody but the
copy, left block 2 exactly as it was, once and with two flushes in a
row, so the disk's witness said nothing. On Mac OS 8.1 the block 2 a
copy took was ten seconds and five writes behind the one the same disk
had two seconds later, with nothing else of the volume different. The
record moves at once where the block may not move at all.

*The machine is held for the length of the copy.* Nothing in it calls
`SystemTask`, and between two pieces it asks only whether the user wants
to stop. That question was asked with `GetNextEvent`, as the expansion's
box and the walk's asked it, and the ruling was to keep that unless a
writer was MEASURED getting in through it. One was: under 6.0.8's
MultiFinder at the Plus's own speed, a program behind the panel writing
to the startup disk twice a second made 103 writes in the 53 seconds the
panel spent copying that disk, and the comparison said so
(`VERIFIED.md` § `A volume made into a disk image (2026-12-24)`). So the
one function all three boxes share, `mm_mac_box_stop`, takes its event
with `GetOSEvent` instead (12: one function, not a second poll). The
price is the ruling's own: an expansion and a folder's walk no longer
give background programs time either.

*The one bit.* Mounting an HFS or HFS+ volume clears "unmounted cleanly"
in memory, the next flush writes that to a disk that can be written, and
unmounting sets it again unless the volume is write-protected (read, the
Plus ROM's source). A copy of a mounted volume is of one nobody will
unmount, so the bit is set **in the image, never on the disk**, and only
where the System could write the volume: a locked volume's image is the
disk byte for byte, whatever its last writer left. MFS has no such bit.
It is the only byte of a file system this program changes: a fixed place
in a block it has just read from the volume, behind that block's own
signature (39). No catalog is read, so "never READ an HFS+ volume inside
an image" (38) stands as written.

*And the bit is left clear where block 2 is behind* (the same ruling).
An unmount writes the File Manager's record into block 2; where the
record is ahead of the block as the copy begins, the block in the image
is not what a clean unmount would have left, and saying it was would
spare the Macintosh that mounts the image the very check it needs. So
there the image is exactly what the disk held, bit clear. Nothing from
the record is written into the image. An HFS+ volume's record is not
compared, its meaning being unmeasured, so there the bit is set as
before: accepted until a 9.2.2 run measures the record (the maintainer,
2026-12-25; `OPEN_ITEMS.md` 2.59).

*And it is written last, only into a copy nothing wrote to* (the
maintainer, 2026-12-25). The machine is held for the copy, and no
program has been seen to write during one; what could is code that asks
nobody (a call queued before the copy, a task at interrupt time). A copy
that ends with "The volume was changed while its image was being made"
is not the volume at one moment, so its image does not say "unmounted
cleanly". Every block therefore goes into the file as the disk has it,
and the bit is written when the copy is over and both witnesses agree
(`mark_image`, `mac/mm_volimg.c`). A Disk Copy 4.2 file's checksum is of
the data as the file holds it, so a writable floppy is summed twice as it
goes by, with the bit and without.

*Measured once built* (6.0.8, the rebased code): the record does see the
file a diagnostic build creates mid-copy, which the disk's block does
not, and the box says so; an idle copy moves neither. But the record's
WRITE COUNT is ahead of the block's on every flushed, idle volume, the
other six numbers agreeing: counted, it left the bit clear on every
writable HFS volume, and the bit the ruling above sets was never set.
**So the write count does not decide "behind"** (the maintainer,
2026-12-25). The date, the two file counts, the root's file count, the
next file number and the free blocks do: the bit is set on a volume
nothing is using, and left clear where one of those six differs, as the
date does on 8.1. The count is still among the seven compared before and
after a copy, where it is the first thing a write moves
(`mm_volimg_behind`, `src/mm_volimg.c`).

*What then counts as the image being right* (ruled the same day): the
disk, with the one bit set and nothing else different; or, where the bit
was left clear, the disk, with nothing different but block 2's
modification date and write count, which the System writes afresh within
seconds. Any other byte is a failure (`tools/vmac/volimg.py`,
`compare`).

*What is copied is the drive's blocks, as its driver hands them.* How
many is the drive queue entry's word, and its second word where the
entry's type says there is one. A floppy's entry has no size
(`MACOS-NOTES.md`): `.Sony` is asked for its list of formats, in which
the disk's own is marked, and a driver without that call for the
two-sides byte of its status. A drive shorter than its file system says
it is, is refused (19); so is an HFS or MFS volume whose block 2 does not
carry the three numbers the File Manager holds for it, because then the
drive's block 0 is not the volume's. A CD is the same drive's blocks: on
a disc with a partition map that is what the CD-ROM driver chose to
present, not the whole data track (*hypothesis*: no CD has been made
into an image yet, `BENCH.md`). More than 2 GB is refused.

*Refused by name, before any question*, and gathered into the one box at
the end of a drag: a volume of ours ("That volume is a mounted disk
image."), a volume with no drive queue entry, which is what a file
server's is ("That volume has no disk driver."), a disk that is out of
its drive, one too large, one whose size nothing says.

*The format.* A floppy disk — `.Sony`'s, of one of the four sizes — is
saved as Disk Copy 4.2 would save it, type `'dImg'` and creator `'dCpy'`,
with both checksums: 400K and 800K with their tags, read with `.Sony`'s
tag buffer set for one read at a time, 720K and 1.4 MB without. Every
other volume is a raw image, typed as an expansion's file is.

*Several items in one drag* are taken in turn, as files are. Each volume
gets its own question; Cancel, at the question, in Standard File or in
the progress window, leaves that volume and goes on to the next item.

*The destination* is never the volume being copied. The file is created
at its whole size before a block is read, which is what says there is no
room (`mm_mac_expand_create`); stopped or failed, it is deleted
(`mm_mac_expand_end`). A block that cannot be read stops the copy, is
named, and nothing is saved: an image that looked whole and was not is
decision 19's failure.

*It is not 43's copier.* What 43 took out was the installer's: files
copied into a System Folder. This copies one volume's blocks into a file
the user names, installs nothing, and is the one exception `CLAUDE.md`
now names beside that rule.

*The cost.* The module `'MMvi'` (0) (`mac/mm_volimg.h`), 8084 bytes,
loaded for a dropped volume and released after, with its own copies of
the destination file's code and of the bar, so that `'MMex'` is not
held; and one block for the length of a copy: twelve sectors, the
longest GCR track, their tags, and the two blocks kept for the
comparison (8700 bytes in the diagnostic build, which is the one that
measures: `run8700`, on `aa300f1`; the ordinary build's is less by the
diagnostic's extra bytes, not measured). The panel's own code grew by
268 bytes. `.MacMount` is
unchanged.

*The floor, measured on the rebased head* (34): 195 KB of the Finder's
heap left free with both held on System 4.1 at 512 KB, every case run
there passing; and 7894 bytes of the zone a cdev shares with the system
heap under 6.0.8's MultiFinder at 512 KB, where a floppy's image was
saved and then not loaded as a row ("Could not read the image file."),
as a plain Load Image of an ordinary image is not either, on this branch
and on main (`VERIFIED.md` § `What a copy measured`; `OPEN_ITEMS.md`
2.61). With the module at 7828 bytes (8084 now), the diagnostic build's
block at 8694 (8700 now) and the driver resident
from startup (57), which takes 13518 bytes of application memory on 4.1
and 6.0.8. Whether that tier is expected to load an image since 57 is
for the maintainer.

*Not everywhere.* System 7.0 and 7.1 take no drop on a control panel
without Apple's Drag and Drop extension (`finderdrop/README.md`), and a
drop is the only door: the `README.md` says a volume cannot be made into
an image there.

## Scope: the reasoning behind each format line

Moved here from `CLAUDE.md`, which points here.

**In scope for v1:** raw floppy image (`.dsk`/`.img`, 400K/800K/1.4M), a
**MOOF** (decision 52),
Disk Copy 4.2 (84-byte header, tag bytes skipped), raw ISO/CDR, raw HFS
image, `.bin`/`.cue` Mode 1/2352, Mode 1/2448 (the same plus 96 bytes of
subchannel), **Mode 2 Form 1 / XA**, **plain Mode 2**, a **2336-byte
sector** track in either framing, a 524-byte-sector floppy dump, an
**uncompressed DART**, an **uncompressed NDIF** — including a
**self-mounting image**, which is one, and one **cut into segments**,
which is also one — an **uncompressed
UDIF** (`.dmg`), a **Nero image** (`.nrg`) of a single-session disc, and a
**MacBinary wrapper** in front of any of them (the container inside is
detected as if it were alone).

**A Nero image is a WINDOW and not a container**, which is why it costs so
little: its chunk chain says where a track begins and stops, and what is
in the track is detected as if it were alone — exactly as for a MacBinary
wrapper and for a track a cue sheet pointed at. It has to be asked before
the front of the file for decision 46's reason, and the reason it is worth
asking at all is the **pregap**: written disc-at-once, which is Nero's
default and thirty-one of thirty-three real images, the 150 sectors in
front of the volume are IN the file, so such an image had nothing at
sector 16 and was refused outright. A track-at-once one begins with its
volume and mounted flat, chunk chain and all, which is decision 19 again.
More than one session is refused by name (decision 31).

**Every Mode 2 sector but one is a `dataOffset`, and what they cost is
the check rather than the constant.** Form 1's payload is the same
2048-byte logical block a Mode 1 sector carries, eight bytes further in,
past the XA subheader; plain Mode 2 has no subheader and its block is the
first 2048 of the 2336 it carries instead. The slot is still 2352 wide
either way, so volume block N is still disc sector N and nothing below
detection knows which it was. **Form 2 is the one that is refused**, and
by which: 2324 payload bytes, which no single `dataLength` can describe
alongside Form 1's 2048.

**A track with the sync and header cut off it — 2336 bytes a sector, what
a cue sheet calls MODE2/2336 — is the same two framings with nothing left
to recognise.** A sector begins with its payload, so there is no
signature, and the container is found the way the 524-byte floppy dump
is: try the geometry, and ask whether a volume appeared. Both framings
are real under that one name and the sheet cannot say which, so both are
tried. What confirms one is the **volume descriptor** and never a master
directory block — an MDB is at volume byte 1024, inside the first sector
of either reading, so it is in the same place in the file whichever is
true (decision 45).

**What tells them apart is the sector the VOLUME DESCRIPTOR is in, and a
real disc is what settled that.** The standard writes the subheader
twice, so identical halves mean XA and bit 5 of the submode says the
form — but the obvious rule, take the first sector that says anything,
is wrong twice. An ISO's first sixteen sectors are EMPTY, so a plain
Mode 2 rip has eight zero bytes at sector 0 that are trivially identical
halves; and a pressing plant fills that same system area with empty
**Form 2** sectors, so the first decisive sector says Form 2 about a disc
whose volume is Form 1. Sector 16 answers both: it is the sector whose
payload must be read correctly for anything to mount, and it is the one a
plain Mode 2 track cannot fake. The system area is a fallback only.

**DART is in scope only where it needs no decoder, and the line is the
contract rather than a preference.** DART cuts a floppy into blocks of
forty sectors; a block written with compression "not" is its 40 × 512
bytes of data followed by its 40 × 12 of tags, so an archive whose every
block is stored is a raw image with a gap — one `VExtent`, `sectorSize`
20960 against `dataLength` 20480, and the gap term steps over the tags
exactly as it does for a CD sector's ECC. No new code below detection,
and the driver is unchanged byte for byte. A block that is compressed
cannot be addressed at any price: the byte is not in the file until
something decodes it, the map has no decode step, and the buffer a
decoder needs cannot be allocated in driver context. *What expands one
is the PANEL, into a file the user named, and the mount is then of what
came out (decision 50) — or it is mounted compressed through the panel's
decoder block, as an NDIF or UDIF is (decision 51): its block table is a
list of chunks, one per block, for the same engine. Both of DART's
methods are ours and owe no copyleft decoder anything. Decision 28
is not engaged, because a file the user named is a Save As rather than
state the panel remembers — and unpacking an archive that is not a disk
image is still an unarchiver's job, not this program's.*

A **mixed-mode disc** is in scope as its data track, and the way in is the
`.cue` sheet: the user picks it, it names its image, and it says where the
track starts and stops so the extent map covers that window and nothing
else. Picking the `.bin` on its own gives its first track, since that is
all the bytes can say. Audio tracks are counted and displayed and never
presented (`OPEN_ITEMS.md` §1) — and a disc with **nothing but** audio
on it mounts as a drive with a table of contents, which is decision 31
and is not the same thing.

**And a disc whose ONE VOLUME SPANS its tracks is in scope through that
same sheet**, which names every file the disc is in: the files' bytes end
to end are the disc, so the mount is made of all of them and the volume
is the whole of it (decision 48). That is every CD-i and Video CD, ripped
the way they are distributed — one file per track — and a lone track of
one is refused by name, saying to load the sheet.

**Floppy images are the on-ramp, not an extension.** A raw floppy image is
a single extent; a Disk Copy 4.2 image is a single extent past its header.
**Do not add a "small image fits in RAM" path FOR READING A FILE** — one
extent map for every size, or the duplication this design exists to
avoid comes back. A compressed image read through its decoder is not
that (decision 51): the map is the identity over the volume, and what
differs is one `MMDevice.readBlocks` rather than a second path through
the same question.

**NDIF is in scope where it needs no decoder, which is the DART line and
one thing more.** What Disk Copy 6 writes is chunks: a chunk stored whole
is an extent, and a chunk holding a disk's free space is written as
EMPTY, with no bytes in the file at all — which is not a decoder missing
but bytes missing, so it took a **fill extent** to describe (decision
44). Its block map is a `'bcem'` **resource**, so this is the one
container compiled out of the resource fork rather than out of the bytes
the volume is in, and the one `mm_build_map` refuses by name:
`mm_build_map_ndif` compiles it, and on a Macintosh `mm_mac_container_map`
is what opens the fork. A chunk of any other kind needs somebody else's
codec and is refused by method.

**A SEGMENTED NDIF is that same NDIF too, cut into files.** Its data
forks concatenated are the unsegmented image's, byte for byte, so what
the platform layer hands the core is a reader over the concatenation and
nothing below detection is new. Which file is which segment of which
image is a `bcm#` resource, and the sixteen-byte identifier in it is what
gathers the set out of a folder — never a name. Decision 47, which also
says why only the first segment is held open.

**A self-mounting image is that same NDIF and is not a second container,
which is a thing to know before building one.** An `.smi` is a 68K
application with the block map and the code in its resource fork and the
disk in its data fork, beginning at byte zero of it — so there is no
payload offset to find, nothing to unwrap, and no new code below
detection. What it cost was a **window**: an application's fork holds
thirty-odd resource types against a Disk Copy document's four, so the
`'bcem'` reference is a kilobyte into the resource map, and reading a
fixed 512 bytes from the front of one missed every SMI Apple ever
shipped. The type list is walked a window at a time and the reference
read where it is. **Do not add an SMI container, and do not look for the
image behind the application** — it is not behind it.

**UDIF is in scope on the same line, and what it cost was where to
look.** A `.dmg`'s chunks divide the way an NDIF's do — raw is an extent,
zero and ignore are fill extents, anything else is somebody's codec — so
the format needed no new idea, only a reader for where its table is: a
`koly` trailer in the **last 512 bytes** of the file, naming an XML
property list that holds one base64 `mish` block per region of the disk.
The list is streamed through the caller's scratch rather than held, since
it is as long as the disk has chunks. `mm_build_map` refuses this
container by name as it refuses NDIF, and `mm_build_map_udif` compiles it
— out of the data fork, with no second fork to open.

**A MOOF is in scope by the same two routes, and it is not compressed:**
Applesauce's image of a 3.5-inch disk holds each track as the bits the
drive head read — GCR for 400K and 800K, MFM for 1.4 MB — so a sector is
not in the file until its fields are found on the track and decoded.
That is a compressed image's position exactly, so a track is a chunk
(decision 52). An A2R, the same tool's raw flux capture, is out of scope
and refused by name, and so is a MOOF holding a track as flux.

**A compressed DART, NDIF or UDIF cannot be described by an extent map**,
and detection still refuses each by method: the map has no decode step
and never will. **What the panel does with one is asked at load**: expand
it into a file the user names (decision 50), or — on a machine whose
system heap will hold the decoder — load it as it is and mount it COMPRESSED, read through a
decoder block the panel builds and the driver calls (decision 51). The
codecs are the ones this program has; bzip2, LZFSE, LZMA and NDIF's older
kinds are refused by method in the walk, as before.

**What is on the image is not a reason to refuse it** (decision 55): FAT,
ProDOS, UDF and HFS+ are named, anything else in a container that says
what it is loads as an unknown file system, and the machine answers at
Mount.

**Out of scope is not the same as unrecognised.** A format that is refused
is refused *by name*: `mm_detect` sets `MMImageInfo.refused` and the panel
says "DART: LZH-compressed, cannot be mounted" rather than "Not a
recognised disk image", which is what a user holding 64 KB of noise is
told. The method is named because "compressed" alone would now read as a
statement about DART, and an uncompressed one mounts.
Recognising a format in order to refuse it costs a signature check and
turns "this program does not work" into "this program does not do that".
Anything added to the out-of-scope list is added to `MMFormatId` in the
same commit.

**Detection is by content, never by file extension.** A `.toast` file may
be a CD image or a bare HFS partition dump. An image may carry an Apple
Partition Map, in which case we expose one partition, not the whole file.
There is no exception: a cue sheet is recognised as one by reading it, and
the only file ever opened by name is the one a sheet the user picked names
for itself (decision 30).
