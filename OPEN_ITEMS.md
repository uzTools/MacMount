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

---

## 1. Out of scope, on purpose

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

  Checked against real discs rather than reasoned about: eight `.ccd`
  files read out of Internet Archive redumps of Macintosh CD-ROMs (they
  are in each item's `[LOGS]` zip, 769 bytes each). Two format facts for
  whoever is tempted — a `.ccd` has **no filename field at all**, so it
  cannot name its image; and its `PLBA` is meaningless on `Point=0xa0`
  and `0xa1` entries, where the payload is a track *number*, so reading
  it as an address gives a track starting thousands of sectors into the
  disc.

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

- **A second image-access engine for modern systems.** The System 6 path
  is correct and sufficient on 9.2.2.

- **Double-click to mount, drag-onto-icon, type/creator claiming.**
  Deferred ergonomics. (Dragging a file onto the panel's own *window* is
  a different thing and is built — §2.10.)

- **Auto-mount at startup.** It was in part 2 for four milestones on the
  strength of one observation — System 6 never blocked it — which is a
  feasibility note standing in for a value argument nobody made.

  **What it spends is the floor.** An `INIT` is resident code in the
  System 6 system heap, the heap that has room for one mounted volume
  and no more (decision 40). Auto-mount spends that heap, and one of the
  mount slots, so the user need not click: it trades the thing that was
  hard to get for the thing that was never hard. **And it would be the
  first persistent state in the program** — a path can be wrong in every
  way a path can, and each of those has to be resolved at boot with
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

### 2.4 Writing — parked, and what bringing it back costs

Writing is **parked** (decision 36), so everything here describes
something not in the running program. It is an item because it is meant
to come back, and decisions 6–11, 17 and 32 are what it does when it
does.

*Still here, untouched and still passing:* `src/mm_shadow.c`,
`src/mm_merge.c` and their tests. That is the logic, the expensive half
to rebuild. What went is the wiring.

*To reconnect:* give `MMMountSpec` its shadow map, geometry and
reference number back; give `MMDriver` the second map, the bitmap and the
promotion buffer; put `shadow_io` and the two `MMBlockIO` callbacks back
in front of `mm_shadow_read` / `mm_shadow_write`; point
`drvr_setup_device` at `drvr_write_blocks`; restore
`mm_mac_shadow_create` / `_discard`; set `MM_WRITE_IMPLEMENTED` to 1,
which is all the panel needs. The commit that parked it is the archive.
It spends `MM_MAX_EXTENTS` and `MM_DRVR_BOUNCE_BYTES` again, and **it
needs a run at the 1 MB floor before it is believed**, because failing
there is what it did the first time.

What is left, in the order it matters:

- **On System 7, a writable image that already has a `Desktop` file
  stops the machine.** That Finder converts an old-style desktop file to
  a database when a writable volume appears, and the conversion bombs
  before anything is clicked. Read-only on 7 is fine, writable on 6 is
  fine, writable on 7 with no `Desktop` file is fine, and `MMProbe
  --write` on 7 — same driver, no Finder — was green throughout. So the
  driver's I/O is not what is wrong. It was **not** worked around:
  disabling writing on System 7 would mean testing a system version,
  which decision 13 forbids and which would be wrong anyway. What would
  close it is a debugger on the machine at the moment it bombs — which
  means answering this project's one remaining open question.

- **Merging is not built, so changes are discarded at unmount.** The
  state machine exists and is tested as pure logic; nothing drives it.
  **Two costs, and they are not the same size.** Merging in a *later
  session* needs the shadow to survive an unmount: a header with the
  base's fingerprint (decision 10), the bitmap written into it, a place
  in the panel. Merging **at unmount**, which is what a user actually
  wants, needs none of that — the presence bitmap can be read out of
  `dCtlStorage` while the volume is still mounted, both files are open
  so both `MMBlockIO`s are File Manager calls, and `mm_merge_step` moves
  one cluster per call so the panel can show it happening. Do not read
  the second cost onto the first.

  The shadow being volume-indexed makes merge-to-a-copy produce a **raw
  image** whatever the base was. Merging back into a Disk Copy 4.2 file
  means writing through the container's own map and rewriting the
  header's checksum — both application-context arithmetic, not the
  driver's problem.

- **Writing straight to the image is possible and deliberately not
  done.** The code makes it look free: `shadow_io` is generic over which
  map it is handed, so a direct write needs no shadow file, no bitmap
  and no second map. What stops it is decision 1's reasoning — a
  read/write mount dirties the image *even when the user touches
  nothing*, because HFS rewrites the master directory block and the
  Finder writes window positions. The shadow is what makes a mount you
  did not mean cost nothing.

- **Writes take the synchronous path**, and so do the reads of a
  shadowed mount, because a written block has to read back as what was
  written and only the bitmap knows which those are. Decision 14 keeps
  the synchronous path canonical anyway, and a floppy image — the case
  that matters — is already fast.

- **The bitmap ceiling was 128 MB** and comes back with the bitmap;
  whoever reconnects it chooses the number again. Raising it is not
  worth doing, because a 650 MB image also needs 650 MB free beside it,
  which is the refusal a user meets first.

- **Contiguity is not knowable in advance.** The VCB counts free blocks
  but nothing says whether any of them are in one run. A shadow in
  pieces is discovered rather than predicted, which costs nothing since
  pieces are fine (decision 32).

- **As many writable mounts as the machine gave mount slots** — the
  bitmap is a field of the mount, so the array grows with the slots
  `.MacMount` took at Open. At the floor that is one.

- **Dragging a writable volume to the Trash leaves the drive queue entry
  behind on System 6.** That Finder ejects *before* it unmounts, so the
  eject arrives while the volume is live, which `drvr_eject` must refuse
  rather than deadlock in. The Finder unmounts anyway; what is left is
  an entry with no volume, which the panel reports and its Unmount
  button clears. Closing it properly means the driver finishing an
  unmount without calling the File Manager, which it cannot do.

- **Nothing chooses the constants at Open time.** `MM_MAX_EXTENTS`,
  `MM_DRVR_BOUNCE_BYTES` and the bitmap are compile-time numbers, so
  decision 34's trade against the floor is paid by every machine
  including the ones with room. Decision 12 would want them chosen from
  `FreeMem` at Open. Cheap, and nothing depends on it.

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

Nothing is open on the file system axis but §2.9. On the container axis:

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

  Three real files written by other people's software do go through the
  suite — a 1995 DiskDup+ MacBinary wrapper, a StuffIt 5 archive and a
  UDIF `.dmg`, fetched by `tools/get_real_samples.py`. All three passed
  first time, which is what the exercise was for: a shape test that only
  ever sees files this repository wrote proves it agrees with itself.

- **The truncated-sheet case has not run on a Macintosh**, since no disc
  has more than ninety-nine tracks and no fixture pretends to. The
  sentence it produces is held to the panel's width by
  `tests/unit_text.c` instead.

### 2.9 MFS on Mac OS 8 and 9

MFS mounts and reads on every System a Macintosh Plus can run. It does
**not** mount on Mac OS 8.1: Apple took MFS out of the File Manager, so
`-58`, and there is no code path of ours to disable. The window
exactly: **7.5.5 and earlier read and write, 7.6 and 7.6.1 read only,
8.0 and later nothing.** Mac OS 7.6 needs a 68030, so every System the
floor target can run is inside the read/write window and the loss
appears only on machines that by definition are not the floor target.

**The refusal is said in words** — the panel puts `mm_mount_hint_text`'s
sentence after the number — and the capability is *probed, not
version-tested*: the probe is the mount itself.

**And no period software closes it.** Nothing was found that lets Mac OS
8 or 9 mount an MFS volume. That is the asymmetry that makes ISO 9660's
precedent not apply: writing our own ISO 9660 file system was cancelled
because Apple's Foreign File Access already existed and the panel could
install it. **For MFS there is nobody's module to install — but the slot
such a module goes in is Apple's, and the panel already installs the
thing that reads it.** That is the third route below, and it did not
exist in this section before.

**Mounting one is a recorded limitation with nothing queued against
it** — decided rather than deferred by inattention. What the four routes
would cost, written down so returning to it is a decision and not a
re-investigation:

**The measurement both hook routes waited on has been made, and they
survive it.** Whether Mac OS 8.1's File Manager offers our drive queue
entry to `ToExtFS` at all — or decides `-58` before anybody else gets a
look — had never been asked. It does offer it: `mfs_400k.img` on the
Quadra gives `extfs calls 1`, on `_MountVol`, for our drive, while
`hfs_800k.img` on the same machine and build gives 0 and mounts. A
volume the File Manager knows never reaches the hook; the one it does
not know is handed over. `VERIFIED.md`, the 8.1 section, has both runs.

*And the ambiguity that measurement also settles:* the `-58` in that row
is MMProbe's stub declining, not the File Manager refusing. The File
Manager's own `-58` is the `--extfs` run beside it. Same number, two
speakers, and telling them apart is what the stub is for.

- **Write an MFS file system for Apple's File System Manager.** The
  route to try first, and the newest thing in this section: FSM is
  Apple's *documented, supported* mechanism for adding a file system to
  a Macintosh, rather than the low-memory hook the next two routes patch
  by hand. Its interface was published — the **File System Manager 1.2
  SDK**, which is archived and downloadable — and Apple's own File
  Manager documentation gives the honest size of the job: a minimal
  foreign file system implements **over forty** file-system routines.

  *It is present exactly where MFS is missing, and absent exactly where
  it is not needed.* `Gestalt('fsm ')` answers **512** (2.0) on Mac OS
  8.1, **528** (2.1) on Mac OS 9.2.2, and **-1** on a System 6.0.8 Plus
  at the 1 MB floor — in the same run in which that Plus mounts an MFS
  volume out of ROM. So decision 13's capability gate is the feature's
  own availability, with nothing of ours to write and nothing to keep
  true; and decision 34's floor budget is untouched, because the floor
  can never take this path.

  *The SDK is in hand, and it is a real interface rather than a rumour of
  one:* `FSM.h`, `FSM.a`, `FSM.p`, a glue library, and a 668 KB guide
  whose text extracts. `File_System_Manager_1.2_SDK.hqx`, MD5
  `a7d18a2c8826c58875b7d5bfb805ff05`, from the Macintosh Garden mirrors —
  fetched by URL and checksum like every emulator asset, and not carried
  in this repository.

  *What it says, and each of these removes a cost this section had been
  carrying:*

  - **Registration is a documented call.** `InstallFS(FSDRecPtr)`, with
    `RemoveFS`, `SetFSInfo`, `GetFSInfo`, `InformFSM`, `InformFFS`. An
    `FSDRec` carries the file system's ID, name, `FSSpec`, a globals
    pointer, a communication proc, and two component interfaces. **So
    there is an uninstall**, and the "must decline safely for ever, with
    its storage still valid" hazard of the hand-patched route below does
    not arise.
  - **You declare which families you answer**: `hfsCIDoesHFSMask`,
    `hfsCIDoesAppleShareMask`, `hfsCIDoesDeskTopMask`. A read-only MFS
    declares HFS alone and is not asked the AppleShare or Desktop
    Manager selectors — which is what bounds Apple's "over forty", a
    figure the guide states in those words and which is quoted here from
    it rather than estimated.
  - **FSM supplies the bookkeeping.** VCB, FCB and WDCB allocation and
    lookup, path parsing, volume determination, eject, and the system's
    own block cache (`UTGetBlock`, `UTReleaseBlock`, `UTCacheReadIP`),
    all through one trap. That is most of the expensive half of writing
    an external file system, already written, and it is the reason this
    route is cheaper than the one below rather than merely more
    respectable.
  - **And the fit worth noticing:** those cache calls take a
    `log2PhyProc` — a logical-to-physical mapping procedure the file
    system supplies. That is `mm_map_locate` under another name. The
    thing FSM asks a file system for is the thing this program is built
    around.
  - **The calling conventions are ones this toolchain has already
    done.** `FSM.h` is inline traps and `pascal` callbacks, and
    `MACOS-NOTES.md` records both working under Retro68 for the drag
    receiver.

  *The gating question is answered, on both systems, by a stub file
  system in MMProbe:* build a File System Descriptor, `InstallFS` it,
  **`SetFSInfo` it with the enable bit set** — `InstallFS` stores a
  component switched off, and nothing dispatches to one until the file
  system switches itself on — and FSM dispatches `_MountVol` for our
  synthetic drive queue entry to its HFS component proc. Mac OS 8.1 and
  9.2.2, installed at runtime from an ordinary application, no
  extension, no restart, and with the drive queue entry exactly as the
  driver already builds it: `dQFSID` zero, nothing told to FSM. Eight
  earlier variants were silent for want of that one call; `VERIFIED.md`
  has every run, including the one that read FSM's own list and found
  the missing bit.

  *What the runs established beyond the yes:* Foreign File Access is not
  an FSD and no model; **Mac OS 9's own ISO 9660 support is one**,
  `idSector` −1, reading our drive through our driver to identify a
  volume — the working example of the shape this takes. Marking the
  drive `fsmGenericFSID` also reaches us, skipping the ROM's attempt,
  and is a choice for the build rather than a requirement of the route.
  The FSD's globals and alternate stack belong in the system heap,
  which the guide requires and the stub does.

  *And the file system exists.* `mac/mm_fsm.c`: read-only, one
  directory, the format through `src/mm_mfs.c`, the disk through our own
  driver, and every byte of its memory from the globals pointer FSM
  hands back on each call and the VCB extension FSM allocates per volume
  — no C globals, so that it can be hosted by something other than an
  application without being rewritten. Hosted by MMProbe today. On Mac
  OS 8.1 it mounts `mfs_400k.img` and the 1986 floppy, lists the root by
  index, opens a file by name, reads it back and unmounts, through the
  probe's own read-through path — the one that proved HFS.
  `VERIFIED.md`, the 8.1 section, has both runs, and the 9.2.2 section
  has the same on a Power Macintosh G4.

  *What remains, in the order to take it:*

  - ~~Mac OS 9.2.2~~ — run, and it mounts, lists, opens, reads and
    unmounts exactly as 8.1 does; FSM 2.1's `UTAllocateFCB` and
    `UTResolveFCB` hand back a file control block this code can use
    even though `FSFCBLen` is 4 there. `VERIFIED.md`, the 9.2.2 section.
  - **The Finder.** It asks more than the probe does: the Desktop
    Manager, which this declares it does not do; `GetVolParms`, answered
    minimally; icons through `ffsGetIconMessage`, answered "unknown";
    Put Away, which is `Eject` then `UnmountVol`; and whatever the two
    unattributed `-43` opens after every mount are. Apple's "over forty
    routines" is the Finder's list, not the probe's, and this answers
    about twenty.
  - **The host, and it is not simply the driver.** Decision 41 says the
    driver is the only thing with a session's lifetime, and that holds.
    But decision 36 says code in the `DRVR` is System 6 system heap
    whether or not any path reaches it — and no path on the floor can
    reach this, because the floor has no FSM. So the shape is a code
    resource loaded into the system heap **only where `Gestalt('fsm ')`
    answers**, beside the driver rather than inside it, detached and
    locked the way the driver is. The floor then pays nothing, which is
    decision 34 obeyed by making the cost conditional, as decision 38's
    node buffer did.
  - Names compare exactly and then ASCII-folded, not through the ROM's
    table; a name that misses is a file not found rather than another
    file. Dates pass through as the disk holds them.

  Apple's own warning stands unedited for the Finder half: developing a
  foreign file system "is both a difficult and time-consuming process".

- **Write an MFS external file system, in `ToExtFS` directly.** What
  this section said to do before FSM was found, and now the fallback to
  it: the same idea without the supported interface, the same forty-odd
  answers, and the chaining hazard below to manage by hand rather than
  by Apple's dispatcher. It mounts without depending on anybody. The hook machinery exists (`mac/mm_extfs.S` sits
  in `ToExtFS` as a measuring stub); what would go behind it is an MFS
  directory reader plus the File Manager calls a Finder makes of a
  volume. It runs in File Manager context so it may not call the File
  Manager; its reads go through our own driver at composed offsets.
  Gated by capability so it never loads on a Plus — where the ROM reads
  MFS already, and ours would be decision 12's second implementation
  with the wrong one under test.

  *The driver hosts it, and the panel cannot.* `ToExtFS` is jumped
  through at moments nobody chooses, so the address in it has to be
  valid until the machine restarts. That is not a lifetime a cdev has,
  and the failure is the one `install_driver` already guards with
  `DetachResource`: a resource file closing under an address the File
  Manager still holds, and a machine that stops with nothing reported.
  The driver is in the unit table from the first Open until restart, its
  code is detached, locked and unpurgeable, it has no A5 world, and its
  storage never moves — decision 41's argument unchanged. So the hook is
  an entry point in the driver's code with the storage pointer filled in
  at install. "Keep the panel open in the background" is not the
  alternative it looks like: under System 6 the panel is closed to get
  any work done, and a mounted volume already outlives it.

  *And it chains rather than overwrites.* The stub stores our address
  and answers `-58` to everything, which is right for a measuring stub
  in a boot shell with nothing else installed and wrong as shipped —
  7.5.3 carries Apple's whole CD-ROM stack, and a hook that swallows
  volumes it does not want would break ISO mounting for everybody. Save
  the previous `ToExtFS` and jump to it on the decline path. Taking the
  driver's lifetime also means there is no uninstall, so it must decline
  safely for ever, with its storage still valid, long after the last
  volume of ours has gone.

  It is the largest single piece of work this project could take on, and
  it buys one file system on the two systems least likely to be holding
  one. If it is ever written, the format reference is Apple's own
  **MFSLives** — Mac OS X only, so none of the code is usable, but it is
  a second reading of the on-disk structures that is not ours.

- **Write an MFS File Access module for Foreign File Access.** The slot
  Apple's `ISO 9660 File Access` and `High Sierra File Access` occupy —
  which the panel already finds and installs by name (decision 39) and
  already tells the user to restart for. It removes the expensive half
  of the route above: FFA owns the volume, so the VCB, the File Manager
  call surface, `ioFDirIndex` enumeration, the Finder's Desktop-database
  expectations and the unmount path are all Apple's, and what is left is
  the format knowledge that both routes need anyway. Two things fit
  better than they had to: FFA is read-only by nature and every mount
  here is read-only regardless (decision 35), and it wants 512-byte
  logical blocks from us, which our drive queue entry already hands it —
  measured, for ISO. It shares the precondition above exactly, because
  Foreign File Access *is* a `ToExtFS` hook.

  *What decides it is whether the interface can be obtained.* It is not
  in Inside Macintosh; it lived in Apple's CD-ROM developer material and
  is in nothing Retro68 ships. Third parties are believed to have
  written modules — Joliet Volume Access is the example, unverified here
  — which says the slot was reachable from outside, though that was with
  the SDK on a desk. **Finding the specification is the first cost, and
  if it cannot be found this is not a route:** inferring somebody else's
  dispatch interface from memory is what the coding rules forbid
  outright, and reverse-engineering FFA's loader is larger than writing
  the hook.

  *And one unknown only a built module can answer:* whether FFA consults
  its modules for a 400K volume carrying no descriptor an optical disc
  would have, or screens it out before any module is asked. Everywhere
  else here a question gets a probe before code is written; this one
  does not, and that is what to weigh against the saving. The smaller
  costs: a fourth artifact in the Extensions folder, support arriving on
  a restart where the driver installs live, and correctness living
  across a boundary only one side of which we can measure.

- **Convert instead of mount** — write an HFS copy, which then mounts
  anywhere. Application context, no driver work. But it writes a new
  file, writing is parked, and it is arguably MacExtract's job.

**The MFS directory reader is common to all three, and it is written.**
`src/mm_mfs.c`: the file directory entry by entry, and a fork's chain of
allocation blocks with the chain checked against the length the directory
gave it — decision 19 on a new capture path. Pure C beside the other
parsers, no allocation, the caller's memory, and nothing of it in driver
context. It is checked on the host and under `qemu-m68k` against our own
fixture and against `fixtures/real/BCSUtilities3.image`, a 1986 user
group floppy whose directory a Macintosh laid out: its header says 27
entries, the walk finds 27, and every fork's chain covers the length its
entry claims.

**Nothing calls it yet**, which is the honest state: it is the half that
can be written here, and both hook routes still wait on the measurement
above. `--gc-sections` drops it from the cdev, which is measured rather
than assumed — the built `MacMount.cdev` is the same 49338 bytes with the
file and without it, so decision 34's floor budget is untouched. What it
is worth on its own is a panel that could say what is INSIDE an MFS image
on 8.1 while still refusing to mount it.

And one smaller thing: **fragmentation has not been run on an MFS
image**, and there is reason to think it need not be — a host file's
runs are a property of the host volume, not of what is inside the image.
Cheap to run if it is ever doubted.

### 2.10 Dropping an image file onto the panel

**Built, both ways, and it installs at the floor.** Where the system has
a Drag Manager, `mac/mm_drag.c` registers tracking and receive handlers
on the panel's window and the Finder does the sending; where it has
none — which includes the floor target — the same file is a *sender*
that patches `_HFSDispatch` and `_FindWindow`, works out which file a
press landed on, and hands the panel a volume, a directory and a name.
Which one runs is `Gestalt('drag')` and nothing else, and both end in
`load_file`, so the panel cannot tell them apart. **A drag may carry
several files either way**: through the Drag Manager the Finder says how
many, and through the sender it is read out of the Finder's own record
for each icon, at an offset measured on the machine (`MACOS-NOTES.md`).
The queue is six deep, the list's own capacity, and a selection larger
than that is refused whole.

**And it is driven by the mouse on System 7.5.3**, the lowest system
with a Drag Manager as standard — which was the last thing this item
asked for and was not the coordinate table it was called. The receiver
had never taken a drop below Mac OS 8.1, and on 7.5.3 it took none: an
`HFSFlavor` ends in a `Str63` and that Finder sends only as much of the
name as the name has, 28 bytes rather than 80, which our size check
refused. The fix is in `mac/mm_drag.c` and the measurement is in
`VERIFIED.md`. **A tier that had never been run is why it was found**,
and the estimate of what adding one costs is why it had not been.

What is left:

- **The declarations are ours, and should not have to be.** Retro68
  ships no `Drag.h` — the whole 68K interface is one trap with a
  selector in D0 — so `mac/mm_drag.c` declares the ten calls it uses.
  `tools/upstream/multiversal-dragmgr.patch` is the fix at the source,
  written and compiled against and **not submitted**: multiversal's
  redistribution rests on its definitions being clean-room from
  Executor, Executor never implemented the Drag Manager, and the
  selector numbers exist nowhere but Apple's header. That is the
  maintainer's call and the patch's commit message puts it to them.

- **On System 7 a placed icon can be picked up from beside itself.**
  The System 7 Finder writes `fdLocation` in a frame its own record does
  not use — 92,62 in the catalog for an icon the record draws at 120,78,
  both files 28,16 apart (`MACOS-NOTES.md`). `file_at` asks the catalog
  first, so a press inside that shifted square but off the drawn icon
  takes the file; a press on the drawn icon outside it falls through to
  the heap and is answered right. Not seen in a run, because neither
  Finder writes the position back during the session — on 6.0.8 and
  7.0.1 alike the catalog still said 0,0 at the drag, and the heap is
  the route that actually ran. What would close it is measuring the
  vector from two placed items when the offset is calibrated and
  applying it to the catalog test, or asking the heap first once it is
  known, at the cost of a sweep per press.

- **System 7 keeps a second kind of item record, and the sender cannot
  read it.** In the 7.0.1 heap dump the image window's items have their
  drawn position a fixed 82 bytes before the name, which is what
  `calibrate` measures and `heap_item_at` reads — and that holds for an
  image the Finder laid out by itself in a window nobody had arranged
  (`panel.py --drop --fresh`, mounts). The Control Panels folder's items
  in the same dump are different: a grid position at a fixed distance
  from the start of a **variable-length** record, so at a different
  distance from each name, and no offset before the name reads all of
  them (`MACOS-NOTES.md`). Nothing in that window can be dragged by the
  sender, the idle calibration on it settles on an impostor (−98) that
  the next drag from a readable window corrects, and which windows get
  which kind is not known — the boot volume's root window is a third
  pattern. What would close it is a heap spike with three windows open
  at once (the boot root, a folder on the boot volume, a folder on
  another volume) and the record starts found by their grid positions
  rather than their names. It is safe as it stands: the failure is a
  refused drag, never a wrong file.

- **A folder of more than eight unplaced items can only calibrate on
  the first eight.** `calibrate` reads `kCalItems` names before it
  sweeps, so a drag from the ninth item alphabetically, with the offset
  not yet final, has nothing under the pointer among the names it knows
  and is refused — safely, and only until some press from the first
  eight has fixed the offset.

- **A folder window opened after the panel, on a volume the Finder has
  already read and cached**, has no answer. Same shape as the
  volume-window defect one level down. Not seen, because a folder read
  is what fills the ring; written down because the volume case proves
  the assumption can fail.

### 2.11 On Mac OS 9.2.2 nothing holds the image file open once the panel closes

A limitation of that system rather than a defect of ours, written down
because the code above it looks like it should work. `.MacMount` keeps
the image file open for the length of a mount, and that open file is
what stops the image being deleted out from under a mounted volume. On
every tier below Mac OS 9 a cdev is a code resource inside somebody
else's application, so the file outlives the panel. **On 9.2.2 the panel
is its own process**, so closing it closes the file.

**What is left is the locked bit, and it is not nothing.** Loading sets
it, nothing here clears it, and the Finder refuses to delete a locked
file without a trip to Get Info. So the ordinary accident is still
refused; what is lost is the stronger guarantee. What neither ever
stopped is a disk optimiser moving the file's blocks under a mounted
volume, which is true on every tier.

The volume goes on working — the driver reads the host disk at composed
offsets and never touches the file — and the panel still matches the
volume to its row, because the driver carries the image's identity
rather than only its reference number.

**What would close it** is a resident process of ours holding the file,
which is exactly what decision 40 and the auto-mount refusal both rule
out. So this is more likely to stay a limitation than to be closed — in
which case what it needs is a sentence in the panel on that system, not
code.
