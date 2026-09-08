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

- **Compressed images** — NDIF, UDIF/`.dmg` and **DART**. Chunked
  decompression breaks random access without a cache, and NDIF's block
  map lives in the resource fork. DART is named rather than left
  unmentioned because it is the format a user of these machines is most
  likely to be holding — it was Apple's own floppy archive format. Being
  out of scope is not the same as being unexpected; it is refused by
  name.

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

### 2.7 Companion log reader

- **A wrapped ring has never been displayed on a Macintosh.** The
  longest log a run has produced is 224 bytes of 2048, so neither the
  dropped leading fragment nor the "showing the last N of M lines" tail
  has been seen there. Both are `mm_log_tail`, in the core, covered by
  `test_log_tail` on the host and under qemu — which is why that
  arithmetic is in `src/mm_log.c` and not in the app. Reaching it on a
  Macintosh means about 157 log lines where the longest run produces 18:
  a dozen mount-and-unmount cycles of clicking, for a branch a unit test
  already covers. Not worth a run yet; worth knowing the number.

### 2.8 Image formats

Nothing is open on the file system axis. On the container axis:

- **No real DART archive has been through it**, which is the format a
  user is most likely to be holding, so that refusal is still checked
  against a header `tools/make_fixtures.py` writes. You cannot search
  for one — archive.org does not index filenames, DART is commonly named
  `.image`, and the format has no magic number — but archive.org serves
  range requests, so `tools/find_dart.py` asks each candidate for its
  first four bytes and applies the same three-field test
  `src/mm_detect.c` does. Looked through, nothing found:
  `all-mac-os-system-6-disk-images` (49 candidates, all of them) and
  `ClassicMacImages` (300 of 863). Add to that list rather than
  searching the same ones again. Whoever simply *has* one should point
  the panel at it.

- The truncated-sheet case has run: `cd_over99.cue` describes a hundred
  and five tracks, `tools/make_fixtures.py` writes it, and it loaded on
  System 6.0.8 at the floor. Nothing about the sheet is open any more —
  what the run found is §2.17 below, and it is not about cue sheets.

### 2.17 The track sentence does not fit on a row

`describe_tracks` builds "1 data, 2-3 audio, 0:02" and `describe_image`
appends it to the row's middle line, which is **183 pixels** — and the
description in front of it ("2352-byte CD track, ISO 9660, 46K") already
fills them, so `fit_line` cuts the whole sentence away. Every CD row on
System 6.0.8 ends `46K, …`, and CLAUDE.md's "audio tracks are counted and
**displayed**" is true of the first half only.

It is a regression and the seam is visible in the comments: the sentence
had the volume line to itself while the panel held one image, and the
list (decision 40) took that line away without anybody re-reading the
row. `VERIFIED.md` went on quoting the old panel's two lines for four
milestones, which is what let it stand.

What would close it: somewhere for the sentence to go that a row's width
does not decide. The choices, none of them costed — a third line per row
at 31 pixels each against five rows and a fixed panel rectangle; the
sentence on selection, in the item at DITL 3 that is empty and 63 pixels
wide; or shortening the description, which is the same wall one word
further along. Whatever it becomes, the thing to photograph is a
mixed-mode disc's row on the floor, because that is where the width bites
and where a host test cannot see it.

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
