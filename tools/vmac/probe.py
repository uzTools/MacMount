#!/usr/bin/env python3
"""probe.py — run MMProbe on an emulated Macintosh Plus, end to end.

Builds the two disks the probe needs, boots System 6.0.8 into it with no
Finder, and photographs the report it draws.

    tools/vmac/probe.py                       # 4 MB
    tools/vmac/probe.py --mem 1M              # the floor target
    tools/vmac/probe.py --image fixtures/dc42_800k.image
    tools/vmac/probe.py --system 7            # System 7.0.1, same Plus

What MMProbe answers is the one question the Linux tests cannot: where the
image file physically is, and whether the composed map really names those
bytes. It reads the same block through the File Manager and through the
host disk's driver at the composed device offset, and compares. The machine
is the oracle; nothing is asserted here.

The image goes on its OWN volume, freshly formatted, so that the file is
contiguous and the question is only about the map.

    tools/vmac/probe.py --fragment         # and the opposite question
    tools/vmac/probe.py --deep-tree        # ...out of a two-level tree

--fragment builds that volume with its free space deliberately in pieces,
so the file lands in more runs than an FCB can hold and the capture has to
go through the extents overflow B-tree to find the rest. That is the
ordinary case on a real machine, not the exotic one: a file copied onto
the stock System 6 volume lands in four runs and an FCB holds three.

--deep-tree goes one further and puts enough other fragmented files on
that volume to fill a B-tree leaf, so the tree grows a root index node
above it and the capture has to descend rather than read the one leaf it
starts at. One fragmented image gives a tree exactly one leaf deep, so
that branch is otherwise covered on the host only.
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))

import guard                                                # noqa: E402
from run import sparse_copy                                 # noqa: E402
from hfsvol import (make_volume, make_fragmented_volume,   # noqa: E402
                    fragment_geometry, extents_overflow, file_runs)

VMAC_HOME = os.environ.get("MM_VMAC_HOME", os.path.join(REPO, "vmac"))

# Must match IMAGE_VOLUME and IMAGE_NAME in mac/mm_probe.c.
VOLUME_NAME = "MMTest"
IMAGE_NAME = "Test.img"

# Apple's external file system, unpacked by setup.sh.  The order matters
# only in that Foreign File Access is the INIT and the other two are the
# modules it goes looking for.
EXTFS_FILES = ["Foreign File Access",
               "High Sierra File Access",
               "ISO 9660 File Access"]

# Where an extension lives, which is the one thing about installing one
# that is not the same on the two systems: System 6 has no Extensions
# folder and loads INITs straight out of the System Folder.
EXTFS_FOLDER = {"6": "System Folder",
                "7": "System Folder:Extensions",
                "7.5": "System Folder:Extensions"}

# The stock system images setup.sh fetches.  Same emulated Macintosh Plus,
# same 68000, same ROM for both — so anything that differs between them is
# the operating system and nothing else, which is what makes running both
# worth the trouble.
SYSTEMS = {
    "6": ("System6.hfv", "1M"),
    "7": ("System7.hfv", "4M"),   # System 7 will not boot in 1 MB
    # System 7.5.3, the last line a Macintosh Plus will run.  Same 68000,
    # same 128K ROM again — so this is the third System on one machine and
    # nothing else has changed.  It is 7.5.3 and not the 7.5.5 OPEN_ITEMS
    # 2.5 names: 7.5.5 ships as an updater to be run on a booted machine,
    # and what is pinned here is a disk that already boots.
    "7.5": ("System75.hfv", "4M"),
}


def run(*args, **kw):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape", **kw)
    if r.returncode != 0:
        raise SystemExit("probe: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--mem", default="4M", choices=["1M", "4M"])
    ap.add_argument("--companion", default=None,
                    help="a second file to put on the test volume UNDER ITS "
                         "OWN NAME, for pointing MacMount at a .cue sheet: "
                         "the sheet names its image, so the image has to be "
                         "there under the name the sheet uses")
    ap.add_argument("--system", default="6", choices=sorted(SYSTEMS),
                    help="which stock system image to boot (default 6)")
    ap.add_argument("--speed", default="", choices=["", "1x"],
                    help="1x: the emulator paced to a real Macintosh Plus "
                         "rather than run flat out, for a run whose answer "
                         "is a time (TickCount) rather than a screen")
    ap.add_argument("--shots", type=int, default=1,
                    help="photograph the screen this many times, evenly "
                         "spaced, rather than once at the end -- so a long "
                         "run that dies part way still has its last frame")
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMProbe.bin"))
    ap.add_argument("--unwrap", action="store_true",
                    help="copy the image as MacBinary rather than as bytes, "
                         "so it lands on the volume as a TWO-FORK file.  "
                         "For an NDIF that is the whole question: its block "
                         "map is a 'bcem' resource, and unwrapped it is in "
                         "a fork only the File Manager can open")
    ap.add_argument("--track", action="append", default=None,
                    help="another TRACK FILE of the disc, repeatable and in "
                         "the sheet's order, put on the volume under its "
                         "own name and copied as BYTES: a track file is a "
                         "data fork and nothing else.  For a disc whose one "
                         "volume spans its tracks, where the sheet names "
                         "every file and the mount is made of all of them")
    ap.add_argument("--segment", action="append", default=None,
                    help="the OTHER segments of a cut-up image, put on the "
                         "volume beside the one --image names.  Copied as "
                         "MacBinary like --unwrap, because what says a "
                         "file is a segment is a 'bcm#' RESOURCE.  They "
                         "keep their own names while the image is renamed "
                         "to Test.img, which is not an accident: the set "
                         "is matched by the identifier every segment "
                         "carries, so a run where the names have nothing "
                         "in common is the one worth making")
    ap.add_argument("--seconds", type=float, default=30.0)
    ap.add_argument("-o", "--out", default="probe.png")
    ap.add_argument("--work", default=None)
    ap.add_argument("--defer", action="store_true",
                    help="mount through the .MMDefer test driver, so a host "
                         "read is still outstanding when Prime returns, "
                         "which no disk on this emulator does on its own.  "
                         "Asked for with a marker file on "
                         "the test volume, because MMProbe is a boot shell "
                         "with no command line")
    ap.add_argument("--catalog", action="store_true",
                    help="take the catalog route to the image file's "
                         "extents even though this machine's file control "
                         "blocks are readable.  Mac OS 9 is the only tier "
                         "that has no choice, so without this the route it "
                         "depends on is composed and read back on a "
                         "PowerPC and nowhere else.  Asked for with a "
                         "marker file, like --defer")
    ap.add_argument("--floppy", action="store_true",
                    help="put the image on a floppy-sized volume (1440 KB) "
                         "rather than the usual one, to see whether the "
                         "host driver differs")
    ap.add_argument("--extfs", action="store_true",
                    help="install Apple's Foreign File Access and its two "
                         "File Access modules in the System Folder, so that "
                         "an ISO 9660 volume has something to claim it.  "
                         "Also tells MMProbe to leave "
                         "ToExtFS alone, since its measuring stub declines "
                         "every volume and would decline this one")
    ap.add_argument("--selectors", action="store_true",
                    help="install Apple's Foreign File Access as --extfs "
                         "does, and put a PASS-THROUGH tap in ToExtFS in "
                         "front of it: every call the File Manager routes "
                         "to the external file system is counted and handed "
                         "on, so the volume still mounts.  What comes back "
                         "is the call surface an external file system of "
                         "ours would have to serve, and which selectors "
                         "Apple's own declines")
    ap.add_argument("--stock-extfs", action="store_true",
                    help="tell MMProbe to leave ToExtFS alone, and install "
                         "NOTHING — so the question becomes what the System "
                         "image already has. --extfs cannot answer that: it "
                         "installs the modules, so it would report a mount "
                         "on a system that shipped them and on one that did "
                         "not, identically")
    ap.add_argument("--write", action="store_true",
                    help="REFUSED.  Mounted the image for writing into a "
                         "shadow file beside it and checked what a write "
                         "did — PARKED.md 2.4.  The shadow is parked and "
                         "MMProbe no longer has a write mode, so this says "
                         "so rather than booting a Macintosh to find out")
    ap.add_argument("--prebuilt", default=None,
                    help="an HFS volume that already holds the image, used "
                         "as it is instead of building one.  For probing a "
                         "file the MACINTOSH wrote — an expansion's output "
                         "— where the question is about that file's own "
                         "placement and catalog entry and a freshly built "
                         "volume would answer about a different file.  The "
                         "volume must be called %s and the image %s."
                         % (VOLUME_NAME, IMAGE_NAME))
    ap.add_argument("--fragment", action="store_true",
                    help="put the image on a volume whose free space is in "
                         "pieces, so the capture must walk the extents "
                         "overflow B-tree")
    ap.add_argument("--panel", default=os.path.join(REPO, "build", "m68k",
                                                    "MacMount.bin"),
                    help="on System 6, the control panel put in the System "
                         "Folder for its 'sysz'.  A stripped System 6 "
                         "system heap is fixed at boot with about 15 KB "
                         "free, and the driver's Open needs about 18 "
                         "(memFullErr, -108); every user has the panel "
                         "installed, so the probe boots as they do.  "
                         "System 7 grows its heap and gets nothing")
    ap.add_argument("--no-panel", dest="panel", action="store_const",
                    const=None,
                    help="boot System 6 without the control panel: the "
                         "bare heap, where OpenDriver answers -108")
    ap.add_argument("--deep-tree", action="store_true",
                    help="the same, and with enough other fragmented files "
                         "on the volume that the extents overflow B-tree is "
                         "more than one leaf — so finding the image's runs "
                         "means descending through an index node, which "
                         "--fragment alone never does.  Implies --fragment")
    args = ap.parse_args()

    # Refused before a volume is built or a machine is booted.  MMProbe's
    # write mode went with the shadow (PARKED.md 2.4); without this, the
    # Write marker would be put on the test volume, MMProbe would ignore
    # it, and the run would report an ordinary read-only mount as though
    # it had measured a write.  A run that quietly measures something
    # else is worse than one that stops.
    if args.write:
        raise SystemExit(
            "probe: --write is gone with the shadow (PARKED.md 2.4).  "
            "MMProbe has no write mode, and this run would report a "
            "read-only mount as though it had measured a write.")

    if args.deep_tree:
        args.fragment = True

    # A tap in front of nobody measures nothing, so this implies --extfs
    # rather than being combined with it by hand.
    if args.selectors:
        args.extfs = True

    if not os.path.exists(args.app):
        raise SystemExit("probe: no %s — build it with `make macapp`" % args.app)

    sysname, minmem = SYSTEMS[args.system]
    stock = os.path.join(VMAC_HOME, sysname)
    if not os.path.exists(stock):
        raise SystemExit("probe: no %s — run tools/vmac/setup.sh" % stock)

    # A system that needs 4 MB gets 4 MB whatever was asked for, and says
    # so.  Silently running the floor target at a size it cannot boot in
    # produces a blank screen and half an hour of looking at the driver.
    if minmem == "4M" and args.mem != "4M":
        print("probe: System %s needs 4 MB; using 4M rather than %s"
              % (args.system, args.mem))
        args.mem = "4M"

    # A run directory under .tmp/, its disks deleted at the end
    # (tools/guard.py).
    work = guard.work_dir(args.work, "vmac-probe")

    imgvol = os.path.join(work, "mmtest.hfv")
    boot = os.path.join(work, "probe-boot.hfv")

    image_kb = os.path.getsize(args.image) // 1024
    on_volume = [(args.image, IMAGE_NAME, args.unwrap)]
    if args.companion:
        # Under its own name, because the file being picked is a cue
        # sheet and the sheet names this one.  MMProbe opens IMAGE_NAME
        # and the capture follows the sheet from there.
        on_volume.append((args.companion, os.path.basename(args.companion)))
    for extra in (args.segment or []):
        on_volume.append((extra, os.path.basename(extra), True))
        image_kb += os.path.getsize(extra) // 1024
    for extra in (args.track or []):
        on_volume.append((extra, os.path.basename(extra)))
        image_kb += os.path.getsize(extra) // 1024
    if args.defer:
        marker = os.path.join(work, "Defer")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "Defer"))
    if args.extfs or args.stock_extfs:
        # Asked for the same way --defer is: MMProbe is a boot shell with
        # no command line, so a file on the test volume is how it is told
        # anything at all.
        marker = os.path.join(work, "ExtFS")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "ExtFS"))
    if args.catalog:
        marker = os.path.join(work, "Catalog")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "Catalog"))
    if args.selectors:
        marker = os.path.join(work, "Selectors")
        with open(marker, "wb"):
            pass
        on_volume.append((marker, "Selectors"))
    if args.floppy:
        # 1440 KB exactly: a size a Macintosh would call a floppy.  The
        # question is whether Mini vMac serves it through anything other
        # than the emulated .Sony driver it serves everything through.
        make_volume(imgvol, 1440, VOLUME_NAME, on_volume)
    elif args.fragment:
        # Half the volume ends up free, in one-chunk holes, and the image
        # has to fit in what is left.
        chunk_kb, vol_kb = fragment_geometry(image_kb, deep=args.deep_tree)
        make_fragmented_volume(imgvol, vol_kb, VOLUME_NAME, on_volume,
                               chunk_kb, deep=args.deep_tree)

        # And now read back what was actually built, before a Macintosh is
        # booted to look at it.  hfsutils decides where the bytes went, so
        # "the image is in more runs than an FCB holds" and "the tree is
        # deeper than one leaf" are results rather than intentions — and a
        # deep run that quietly got a one-leaf tree would draw the same
        # screen as the ordinary fragmented run and prove the same thing
        # twice.
        depth, records = extents_overflow(imgvol)
        runs = file_runs(imgvol, IMAGE_NAME)
        print("probe: %s is in %d runs; extents tree depth %d, %d records"
              % (IMAGE_NAME, runs, depth, records))
        if runs <= 3:
            raise SystemExit("probe: %s came out in %d runs — an FCB holds "
                             "three, so nothing would touch the overflow "
                             "tree" % (IMAGE_NAME, runs))
        if args.deep_tree and depth < 2:
            raise SystemExit("probe: the extents tree is %d level deep, so "
                             "the root is the leaf and no index node would "
                             "be descended through" % depth)
    elif args.prebuilt:
        # Taken as it is.  Nothing is placed on it and nothing is checked
        # about it here: what it holds is what some earlier run left, and
        # the machine is the oracle for whether that is readable — which
        # is the whole reason for this path.
        sparse_copy(args.prebuilt, imgvol)
        print("probe: using %s as it stands" % args.prebuilt)
    else:
        make_volume(imgvol, max(2048, image_kb * 2), VOLUME_NAME, on_volume)

    mkboot = [sys.executable, os.path.join(HERE, "mkboot.py"),
              stock, args.app, boot, "--app-name", "MMProbe"]
    if args.system != "6":
        # Only System 6 is stripped back to System and Finder, and that is
        # for the 1 MB floor rather than for tidiness.  A System 7 folder
        # stripped that far is a machine that may not boot, and there is
        # no memory pressure to justify finding out.
        mkboot.append("--keep-extras")
    if args.system != "6":
        args.panel = None
    if args.panel:
        # A cdev is all resources, so --resource; and in the System
        # Folder, where System 6's INIT loader reads 'sysz' from.
        if not os.path.exists(args.panel):
            raise SystemExit("probe: no %s — build it with `make cdev`, or "
                             "pass --no-panel" % args.panel)
        mkboot.append("--resource")
        mkboot.append("%s:%s:MacMount" % (args.panel,
                                           EXTFS_FOLDER[args.system]))
    if args.extfs:
        folder = EXTFS_FOLDER[args.system]
        for name in EXTFS_FILES:
            host = os.path.join(VMAC_HOME, "extfs", name + ".bin")
            if not os.path.exists(host):
                raise SystemExit("probe: no %s — run tools/vmac/setup.sh"
                                 % host)
            # --resource, not --data: these are code resources and a
            # data-fork copy of one is an empty file.
            mkboot.append("--resource")
            mkboot.append("%s:%s:%s" % (host, folder, name))
    run(*mkboot)

    # Under a hard limit of its own and reaped as a group, so that this
    # process dying cannot leave run.py's emulator behind (tools/guard.py).
    r = None
    try:
        r = guard.spawn([sys.executable, os.path.join(HERE, "run.py"), boot,
                         "--disk", imgvol, "--mem", args.mem,
                         "--speed", args.speed, "--shots", str(args.shots),
                         "--seconds", str(args.seconds), "-o", args.out],
                        limit=int(args.seconds) + 150)
        r.wait()
    finally:
        guard.reap(r)
    if r.returncode != 0:
        raise SystemExit("probe: " + guard.why(r, "run.py"))
    print("probe: %s (System %s, %s, %s%s%s%s)"
          % (args.out, args.system, args.mem, os.path.basename(args.image),
             ", no control panel" if args.system == "6" and not args.panel
             else "",
             (", unwrapped to two forks" if args.unwrap else "")
             + (", fragmented" if args.fragment else "")
             + (", deep extents tree" if args.deep_tree else ""),
             (", floppy-sized host" if args.floppy else "")
             + (", deferring host" if args.defer else "")
             + (", catalog route" if args.catalog else "")
             + (", Foreign File Access" if args.extfs else "")
             + (", ToExtFS tap" if args.selectors else "")
             + (", whatever the System already has" if args.stock_extfs
                else "")
             ))


if __name__ == "__main__":
    main()
