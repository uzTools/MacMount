# Archaeology

**What this file is for.** The source comments say what the code does and
why it is shaped that way. This file holds the rest: the run that measured
a number, the approach that was tried and abandoned, the failure that
forced a line to exist. Useful, occasionally decisive, and not something a
reader needs in front of them to understand the code.

**It is not a changelog and not a status file.** `PROGRESS.md` says what
each milestone delivered, `VERIFIED.md` what has actually been run,
`MACOS-NOTES.md` the platform facts whose failure mode is a machine that
stops. What lands here is narrower: the archaeology that used to sit
*inside* a function, pushed out so the function reads.

**Entries are keyed by file and function**, so that a comment can point at
one in a single line and a reader who does not care never opens this file.
Nothing here is load-bearing: if an entry contradicts the code, the code is
right and the entry is stale.

---

## driver/mm_drvr.c

### The file header said "a skeleton" for sixty milestones

The original header read *"A skeleton: it compiles, installs, keeps its
state where a driver must, and answers Control and Status correctly. It
does not mount anything yet."* That was true when it was written and
stopped being true at M11. It survived to M75 because a header is the part
nobody re-reads.

### `kMMPresentedBlockSize` was an open question, not a constant

512 was once a `TODO(spike)`: an ISO 9660 volume has 2048-byte logical
blocks, and whether Apple's Foreign File Access would want them from us
decided whether ISO 9660 was a cheap reuse of Apple's stack or a whole
external file system of ours. Answered on the machine — with Foreign File
Access and ISO 9660 File Access installed, an ISO 9660 volume mounts on our
drive queue entry and the File Manager reads a file out of it, presentation
unchanged. A 2048-byte block is four of ours. `VERIFIED.md` has the runs.
It stays a named constant because the next translator to meet this driver
may not be that one.

### `drvr_fill_host_pb`: ioVRefNum carries the DRIVE number

Leaving it unset reads from whichever drive the stack happened to name.
That cost an afternoon on the emulator before it cost anything worse.

### `drvr_pump`: a positive result is `ioInProgress`, not a failure

Treating it as an error settled our own request with 1 as its result, and 1
is what a caller spinning on `ioResult` reads as "not finished yet". The
read never completed, the machine hung, and the driver believed it had done
its job — `busy` back to 0 and `nDeferred` still 0. Nothing on Mini vMac
could show this, because nothing there defers; it took a host written to
answer late (`testdrvr/mm_defer.c`) to reach it at all.

### `drvr_mount`: the drive life cycle, and what each value was measured to do

A real drive is plugged in empty, has a disk put into it, has it taken out,
and is unplugged. This code once did two of those: the drive appeared with
a disk already in it and vanished with the disk still in it, a life cycle
no drive on the machine has.

`diskInPlace` was tried both ways against a System 6 Finder:

- **8** ("non-ejectable disk in place") — dragging the volume to the Trash
  unmounts it.
- **2** ("ejectable") — dragging the volume to the Trash does nothing at
  all; the volume stays where it was. On the floor it stops the machine at
  the drag, 3 of 3.

So the gesture decision 16 asks for works only with 8, which is the
opposite of what the name suggests. What reaches the driver afterwards is a
separate question and differs by system:

- **System 6.0.8** — the Trash produces an eject control call, `drvr_eject`
  runs, the drive queue entry goes. Nothing left over.
- **System 7.0.1** — nothing reaches the driver at all. The volume goes and
  the entry survives with no volume on it, which is what the panel reports
  and what its Unmount button clears.

The ordering and the value were only ever varied together, and it is the
value that breaks System 6. `MACOS-NOTES.md` has the measurements —
including the one this comment had backwards until a System 7 run reached
the same row.

### `drvr_eject`: the refusal that went with the shadow

There used to be a guard in front of the unmount: a volume still mounted
**and writable** came back `fBsyErr`. It went with the shadow (decision
36), because it was only ever about a writable volume. The hazard it
guarded is decision 33 and has not gone away — the File Manager writes the
master directory block on the way out of a dirty volume, and that write is
a Prime request to this driver while this driver is inside a Control call,
so the Device Manager queues it behind the Control that is waiting for it.
Measured on a Macintosh Plus under System 6.0.8, as a machine that stops
with the report half drawn. Nothing this driver serves is writable now, so
nothing is dirty. Put the refusal back with the shadow.

Worth keeping with it: "is a volume mounted here" was answered by reading
the VCB queue out of low memory, which is a read and not a File Manager
call, and is legal where `PBUnmountVol` only conditionally is.

### `mm_drvr_status`: why the drive queue element in `DrvSts` is filled in

Found by dumping MountImage's machine and comparing its answers with ours
field by field, chasing what turned out to be the `_PostEvent` defect
(`VERIFIED.md`). It is not what that hunt turned out to be about, and it
was wrong regardless: `csParam` arrives holding whatever the caller last
had in those 22 bytes, so leaving the five fields alone hands back a queue
link made of somebody else's stack.
