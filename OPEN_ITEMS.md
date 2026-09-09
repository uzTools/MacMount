# OPEN ITEMS

Part 1 is what is deliberately **not** being built, so nobody
re-proposes it. Part 2 is what is missing, and what would close each
item.

`VERIFIED.md` has what has been run and where; this file does not repeat
it. `PROGRESS.md` has what each milestone delivered. `CLAUDE.md` has the
settled decisions.

**When an item is done, delete it** — not struck through, not retitled
"closed". A crossed-out limit still reads as a limit, and a section
headed "done" costs a page to skip. Before deleting, check this is not
the only copy: evidence of a run belongs in `VERIFIED.md`, how it was
reached in `PROGRESS.md`, a platform fact that cost hours in
`MACOS-NOTES.md`, a settled decision in `CLAUDE.md`. Then grep the
section number, because a pointer that still resolves but now means
something else is worse than a dangling one and `tools/check_docs.py`
cannot see it.

**The numbers in part 2 are identifiers, not an ordering, and the gaps
are deliberate.** Source comments and the other documents cite `§2.4` and
`§2.10` by number, so a section keeps its number for life — wherever it
lives, since a parked one moves to `PARKED.md` and takes its number with
it — and a deleted one leaves a hole. **Never renumber to close a gap** — it would silently
re-point every citation at a different item, which is precisely the
failure the paragraph above is about. A new item takes the next unused
number.

**An item says what is missing.** What has been built belongs in
`PROGRESS.md` and what has been run in `VERIFIED.md`, so an entry that
opens by describing working software is an entry that has closed without
anybody noticing.

---

## 1. Out of scope, on purpose

- **Holding the image file open past the panel on Mac OS 9.** `.MacMount`
  keeps the image open for the length of a mount, and that open file is
  what stops the image being deleted out from under a mounted volume. On
  every system where a cdev is a code resource inside somebody else's
  application, the file outlives the panel. **On Mac OS 9.2.2 the panel
  is its own process**, so closing it quits that process and the File
  Manager closes the file with it.

  Closing that would take a resident process of ours, which decision 40
  and the auto-mount refusal both rule out for the same reason: this is a
  panel that remembers nothing between visits, and a daemon holding files
  is the opposite of one. So it stays a limitation.

  What is left is the file's locked bit, which loading sets and nothing
  here clears, and the Finder refuses to delete a locked file without a
  trip to Get Info. **The panel says so on that system and only there** —
  a mounted row restored across a visit reads *"Mounted. Only its lock
  protects it."* — and which system that is comes from asking the Process
  Manager whether the process is ours, never from a version
  (`mm_mac_file_outlives_panel`).

  What neither the open file nor the lock ever stopped is a disk
  optimiser moving the file's blocks under a mounted volume, which is
  true everywhere.

- **Compressed images** — NDIF, UDIF/`.dmg`, and a **compressed DART**.
  Chunked decompression breaks random access without a cache, and NDIF's
  block map lives in the resource fork. DART is named rather than left
  unmentioned because it is the format a user of these machines is most
  likely to be holding — it was Apple's own floppy archive format. Being
  out of scope is not the same as being unexpected; it is refused by
  name, and the name says which method, because that is the one useful
  thing left to say about a file nothing here can read.

  **An UNCOMPRESSED DART is not out of scope: it mounts.** DART's third
  method writes each block whole — forty sectors and then their tags —
  which is a raw image with a gap every 20480 bytes, so it compiles to
  one extent and needs no decoder at all. What separates the two is not
  how expensive the codec is but whether the volume's bytes are in the
  file: they are, or they are not. Expanding a compressed one into a
  scratch file was measured, worked, and was refused — it is persistent
  state outliving a panel that remembers nothing (decision 28), and
  unpacking an archive belongs to **MacExtract**.

- **CD image containers authored elsewhere** — `.nrg`, `.cdi`,
  `.mdf`/`.mds`, `.ccd`/`.sub`. Each is a proprietary descriptor beside
  sectors we could otherwise describe.

  The reason this entry used to give was *wrong* and is written out
  rather than quietly replaced: it said no vintage Macintosh user has
  these. But the user is preserving their shelf of discs now, with
  whatever rips most accurately. **The real reason is that the accurate
  rip already arrives with a cue sheet, and we already mount it.** The
  preservation world standardised on DiscImageCreator, which writes
  `IMG/SUB/CCD/CUE + BIN/CUE`, and the cue beside the ccd names the img —
  so the disc is reachable through decision 30's existing path. What
  `.ccd` uniquely adds is subchannel data and session structure, and
  MacMount presents neither.

  Two format facts for whoever is tempted, checked against eight real
  `.ccd` files rather than reasoned about: a `.ccd` has **no filename
  field at all**, so it cannot name its image; and its `PLBA` is
  meaningless on `Point=0xa0` and `0xa1` entries, where the payload is a
  track *number*, so reading it as an address gives a track starting
  thousands of sectors into the disc.

- **Multi-session discs.** Not missing work — work with almost nothing
  behind it. A rip is made *per session*, because the lead-in holding a
  session's table of contents is not user data and no drive hands it
  over; what a user ends up holding is a single-session image, which
  mounts here already. The formats that can describe a whole
  multisession disc are `.ccd` and `.mds`, declined above. And all eight
  sampled Macintosh discs say `Sessions=1`; period Mac/PC hybrids were
  overwhelmingly single-session with an Apple Partition Map, which
  works.

  What would reopen it: an actual Macintosh disc with `Sessions=2`. The
  presentation question is already answered by decision 31 — the last
  session — and the trap is that a later session's directory references
  earlier ones by absolute disc address, so the volume must still start
  at sector 0 and only the descriptor lookup moves. Take the session as
  a window and you get a volume that lists correctly and reads garbage.

- **UDF**, and therefore packet-written CD-RW discs. A different file
  system, with no support anywhere below Mac OS 8.5 and none at all on
  the primary target. Refused by name — "UDF disc: no Mac OS here can
  read it" — from a signature check at sector 16, on a sector
  `probe_filesystems` already reads. It says *no Mac OS here* rather
  than *not MacMount*, because a user who read the second would go
  looking for an extension that does not exist.

- **HFS+ as a file system INSIDE an image.** The volume an image file
  sits *on* may be HFS+ and is read (decision 38). The volume inside an
  image stays out: it would be a second file system in the layer that
  presents volumes.

- **Reading an MFS volume on a system that removed it.** MacMount
  presents the drive; the volume on it is the File Manager's business, and
  above System 7.6.1 there is no MFS in the File Manager to do it. What
  closes that is **MFS File Access**, a separate product the user
  installs. The boundary between the two is in `MACOS-NOTES.md`, under
  the Mac OS 8 note — MacMount reads a master directory block to name the
  volume in a row, and shares no file, build step or version with it.

- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.

- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. (Dragging a file onto the panel's own *window* is
  a different thing and is built; what is left of it is §2.10.)

- **Auto-mount at startup.** It was in part 2 for four milestones on the
  strength of one observation — System 6 never blocked it — which is a
  feasibility note standing in for a value argument nobody made.

  **What it spends is the floor.** An `INIT` is resident code in the
  System 6 system heap, the heap that has room for one or two mounted
  volumes and no more (decision 40). Auto-mount spends that heap, and one
  of the mount slots, so the user need not click: it trades the thing
  that was hard to get for the thing that was never hard. **And it would
  be the first persistent state in the program** — a path can be wrong in
  every way a path can, and each of those has to be resolved at boot with
  nobody in front of the machine and no channel to report it.

  The one thing it would buy that clicking does not is a volume up
  before the Finder draws the desktop — an alias into an image
  resolving, an application finding its CD at launch. That is the case
  to reopen it on, and nothing else is.

- **Mode 2 / XA CD sectors.** Recognised and refused by name. One
  constant from working, and not claimed until there is a fixture and a
  real disc.

- **Audio tracks, as audio.** Read out of the cue sheet, counted, timed
  and displayed — and that is all. Named here for DART's reason: the
  tracks are on the disc, and a program that says nothing about them
  tells the user there is nothing there. Presenting them would need an
  AIFF header synthesised in front of a track and byte-swapped samples
  behind it, which is a second kind of virtual volume.

- **Making a contiguous copy of an image** — offered as the answer for a
  file in more runs than `MM_MAX_EXTENTS`, the one thing a capture still
  refuses. It was in part 2 for six milestones.

  It writes a file, and writing is parked out of the driver and the
  panel altogether (decision 36), so the copy would bring back the
  machinery whose absence bought 3280 bytes of system heap — for a case
  a user meets rarely. And what it buys is smaller than it was: nothing
  is refused on alignment grounds any more, so this is not an escape
  hatch for anything structural. The user's answer is the Finder's —
  copy the image onto a volume with room and mount the copy, which is
  the same operation with the same precondition, performed by software
  already on the machine.

  Decision 25 still names it as a legitimate *fallback*; what that
  decision forbids is treating it as the fix for fragmentation, and the
  fix was built. Reopen it for a user who meets `kMMErrFragmented` on an
  image they cannot copy — and it arrives with the write path, not
  before it.

## 2. Missing, in the order that unblocks the most

**Parked work is in `PARKED.md`**, with its numbers: §2.4 writing, §2.16
the drag sender's System 7 half — built, measured on the machine, taken
back out, and kept in the detail a rebuild would need.

### 2.17 The sixth row is believed mounted before it is

**Reproduced twice, on main's own panel, at the 1 MB floor.** With five
volumes up, a sixth image is loaded and drawn correctly — `Unload` and
`Mount`, nothing mounted. One row-click later the same row shows
`Unload` greyed and `Unmount`, with no mount having happened, and the
next click therefore tries to unmount and fails: *"A file on the volume
is still open."* So `reconcile` has matched a freshly loaded row to a
volume that is not its own.

**Why it matters more than a display fault.** The buttons act on the
selected row, so a row wrongly believed mounted offers the user an
Unmount aimed at somebody else's volume — decision 40's stated hazard,
that a click can be aimed at something the user cannot see, arriving
through the state rather than through the scrolling.

**What it is not**, and each of these cost a run:

- *Not the heap.* The same floor mounts five volumes and shuts down
  cleanly (`VERIFIED.md`), with the driver holding eight slots.
- *Not a stale branch.* Found on `cap-exp`, reproduced on main's panel.
- *Not the list being full.* It was six of six when it was first seen,
  which was the obvious answer. With `MM_DRVR_MAX_LOADED` at **12** the
  sixth row fails identically.
- *Not the image.* The sixth image was a MacBinary wrapper around the
  same volume as the first, which was the second obvious answer. Run
  again with the order swapped — that file first, an ordinary raw image
  sixth — and the box appears at the same step on the other file.
- *Not the row index, and not any array bound.* **Eight** images load
  clean with nothing mounted: eight rows, scroll bar live, Load still
  offered. `drives[]` is `MM_PANEL_MAX_IMAGES` deep and holds five.

**So the trigger is the number of MOUNTED VOLUMES, and it is five.**
Loading a sixth row with four volumes up is what every earlier run did
and it works; with five up it does not.

*The sharpest thing known about it.* `row_mounted` is `r->volRef != 0`,
and `volRef` has exactly ONE assignment in the panel — inside
`reconcile`'s first loop, in a branch reached only by a row that already
has a `driveNum`. `load_file` builds its row with `row_add`, which zeroes
it. So a row that cannot reach that branch acquires a volume reference
between the load and the next click, and reading the code has not
explained how. It wants the driver's log or a stack probe, not another
reading: `refresh` and `reconcile` both run on the null events in
between, and `row_remove` shifts the array under `pan->sel` without
adjusting it, which is the one place indices and identities meet.

Matching is by identity, `mm_mac_mount_identity` giving a volume
reference and a file number and `row_for_file` looking it up — by number
and never by name, which is decision 37's rule and is normally exactly
right. Two things to look at first, in this order: whether
`mm_mac_mount_identity` can return true having left 0 and 0 behind, in
which case `row_for_file` matches the first row carrying a zero
identity; and whether anything in `reconcile` is sized for fewer drives
than a five-volume machine has in its queue.

**What closes it:** `panel.py --fill` with six images on a build whose
ceiling is at least 6, reaching the shutdown screen with six icons — and
the same run with the sixth image on a *different* host volume, which
would say whether the identity that collides is the file number or the
volume reference.

### 2.18 Loading the same image twice is not refused

Nothing on the load path compares the file being loaded against the rows
already there: `row_add` appends and zeroes, and `load_file` fills the
row in. So two rows can carry the same `(hostVRefNum, fileID)` — and
that pair is the identity everything downstream matches on.

`row_for_file` returns the FIRST match, so the second row's volume is
attributed to the first: the panel would show a row mounted on a drive
it did not mount, and the other still offering Mount. Decision 41's
restore has it worse, since the driver's list would hold two identical
entries and `PBGetFCBInfo` cannot tell them apart either — "by number
rather than by name" stops being safe the moment the number is not
unique. And the mount itself is a second drive queue entry serving one
file: two volumes with the same name, same creation date, same
everything, which is a state a Macintosh has no reason to be in.

**What it should do: refuse, and select the row that already holds it.**
The check is the identity the capture has just computed, against the
rows — a loop over `nRows` and no new state. Refusing by name is the
house style, and selecting the existing row makes it a non-event rather
than an error: the user asked for that image to be available, and it is.

*One case must keep working, and it falls out for free.* A row keeps the
cue SHEET, not the image (decision 30a), so two sheets naming one `.bin`
are two different picked files with two different identities, and both
rows stay legal — which is right, because they describe different
tracks. The comparison has to be on the file the row holds and never on
the image it resolves to.

The drag path needs the same guard: a drop can bring a file that is
already loaded, and it ends in the same loader.

*Not the cause of 2.17* — those runs used two different files — but the
same class of fault, an identity that stops discriminating.

### 2.14 The installer, above the floor

`MacMount Installer` (`mac/mm_installer.c`) has been run on **System
6.0.8 at the 1 MB floor** and nowhere else. Two things follow, and the
first is the one that bites.

**The Control Panels folder branch has never executed.** `install_destination`
asks whether `_FindFolder` is there and puts a control panel in the
Control Panels folder where it is; on System 6 it is not, so every run so
far took the other branch and put MacMount loose in the System Folder —
which is right *there* and wrong everywhere else. What closes it: the
same run on 7.0.1, and `hdir` on `System Folder:Control Panels`
afterwards.

**And nothing has yet mounted an image from a panel the installer put
there.** The install is verified off the disk (`VERIFIED.md`), which says
the bytes arrived; it does not say the Control Panel opens it. What
closes it is a second boot of the disk the installer wrote, with
`panel.py --reuse-boot` pointed at it — the shape already used for
Apple's File Access files.

**The file names for Apple's drag extension are a guess.** `pkg_files_drag`
in `src/mm_text.c` has one name, "Macintosh Drag and Drop", and carries a
`TODO(spike)` saying so. If the release also drops a second file, the
package's all-present test passes on a folder holding one of them and the
installer copies half a product. Read the names off a copy of the disk
before that row is believed.

### 2.10 Dropping an image file onto the panel

Built both ways — a Drag Manager receiver where there is one, a sender
that patches two traps where there is not, chosen by `Gestalt('drag')`.
Driven by the mouse on System 4.1, 6.0.8, 7.5.3, Mac OS 8.1 and 9.2.2;
**System 7.0.1 and 7.1 without Apple's extension are `PARKED.md`
§2.16**, where the sender's System 7 half is parked along with the three
bullets that used to be here — the catalog's frame, the second kind of
item record, and what a calibration of eight items could not do. What is
left:

- **The declarations are ours, and should not have to be.** Retro68
  ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source,
  written and compiled against and **not submitted**: multiversal's
  redistribution rests on its definitions being clean-room from
  Executor, Executor never implemented the Drag Manager, and the
  selector numbers exist nowhere but Apple's header. That is the
  maintainer's call and the patch's commit message puts it to them.
