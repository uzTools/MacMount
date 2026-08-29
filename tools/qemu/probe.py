#!/usr/bin/env python3
"""probe.py — run MMProbe on Mac OS 9.2.2, on an emulated Power Macintosh.

    tools/qemu/probe.py

What it settles, and it is the only tier that can: `CLAUDE.md` says a 68K
`DRVR` runs everywhere "including under emulation on PPC", and until this
ran, nothing of MacMount's had ever executed on a PowerPC.  MMProbe is 68K
code; it comes up under Mac OS 9's 68K emulator and draws its report.

MMProbe is launched out of the boot CD's Startup Items, because nothing on
this tier can be clicked — tools/qemu/mac99.py has why.

WHAT IT CANNOT DO YET, said here rather than left to be read off a
photograph.  MMProbe wants its image on a volume called `MMTest`, and on
this machine there are only two kinds of volume to put one on:

  - **An IDE hard disk.**  Mac OS 9 SEES it — Drive Setup lists it as
    `<not mounted>`, ATA, bus 0 — and does not mount it, whichever bus and
    unit it is on, at 4 MB or at 64 MB, with the partition map
    tools/qemu/disk.py writes.  A disk Mac OS 9 will mount is one Drive
    Setup has initialised, and initialising it means pressing a button.
  - **A second CD-ROM.**  This mounts, and MMProbe finds `MMTest` on it and
    then refuses the capture.  A CD is also read-only, so decision 35's
    lock could not be set on it even if the capture worked.

So the useful half of this run today is the first three lines of the
report: that MMProbe is running at all, on this processor, under this
system.  `OPEN_ITEMS.md` has what would close the rest.

--payload attaches the second CD-ROM anyway, for the session that wants to
carry the refusal further.  It is off by default because a run that stops
on a known failure is a run whose photograph has to be explained every
time somebody looks at it.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))

from bootcd import build                                   # noqa: E402
from hfsvol import make_volume                             # noqa: E402
from mac99 import Machine                                  # noqa: E402

# Must match IMAGE_VOLUME and IMAGE_NAME in mac/mm_probe.c — the same two
# names the other two tiers use, because it is the same MMProbe.
VOLUME_NAME = "MMTest"
IMAGE_NAME = "Test.img"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMProbe.bin"))
    ap.add_argument("--payload", action="store_true",
                    help="attach the MMTest volume as a second CD-ROM.  It "
                         "mounts and the capture then refuses it; see the "
                         "note at the top of this file")
    ap.add_argument("--ram", type=int, default=512, help="megabytes")
    ap.add_argument("--seconds", type=float, default=110.0)
    ap.add_argument("-o", "--out", default=None)
    ap.add_argument("--work", default=None)
    args = ap.parse_args()

    if not os.path.exists(args.app):
        raise SystemExit("probe: no %s — build it with `make macapp`" % args.app)

    work = args.work or os.path.join(REPO, "build", "qemu")
    os.makedirs(work, exist_ok=True)
    out = args.out or os.path.join(work, "probe-macos9.png")

    cd = build(os.path.join(work, "probe922.iso"),
               startup=[(args.app, "MMProbe")])

    payload = []
    if args.payload:
        vol = os.path.join(work, "mmtest.hfv")
        make_volume(vol, max(2048, os.path.getsize(args.image) // 1024 * 2),
                    VOLUME_NAME, [(args.image, IMAGE_NAME)])
        payload = [vol]

    with Machine([], ram_mb=args.ram, work=work, cd=cd,
                 extra_cds=payload) as mac:
        mac.wait(args.seconds)
        mac.shot(out, park=False)
    print("probe: %s (Mac OS 9.2.2, mac99, %d MB, %s)"
          % (out, args.ram,
             "MMTest on a second CD" if args.payload else "no MMTest volume"))


if __name__ == "__main__":
    main()
