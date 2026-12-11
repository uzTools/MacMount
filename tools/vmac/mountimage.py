#!/usr/bin/env python3
"""Drive MountImage on the same emulated Macintosh Plus, for comparison.

NOT A MACMOUNT TEST, and nothing here is ours: MountImage is an INIT/cdev
by Steve Christensen from 1990 that mounts Disk Copy 4.2 images, and this
runs it on the machine our own runs use so that "how many images can be
mounted at once on a 1 MB System 6 machine" has an answer that is not
only about this program.  What it found is in VERIFIED.md; the short of
it is seven, where MacMount allows one.

    tools/vmac/mountimage.py                 # boot, open its panel, stop
    tools/vmac/mountimage.py --mount 8       # and mount that many images
    tools/vmac/mountimage.py --hold [--multifinder] [--allow-changes]
    tools/vmac/mountimage.py --unmount [--multifinder]
    tools/vmac/mountimage.py --eject [--multifinder]

--hold mounts one image, closes the Control Panel, and reads the file
control blocks and the volume list out of the emulated RAM before and
after (leaks.py's instruments), then opens the volume's window from the
desktop; the image's Finder flags are read off the test volume once the
emulator has gone.  --unmount mounts one image and then unmounts it the
way its panel offers, by clicking the mounted slot again and answering
Yes to its "Are you sure you want to unmount this image disk?", while
the Finder shows the volume; then closes the panel and drags whatever is
left to the Trash, reading the RAM after each step.  --eject mounts one
image, closes the panel, selects the volume and chooses the Finder's
File > Eject, then drags what is left to the Trash.  --multifinder keeps MultiFinder and the DA Handler,
at 4 MB, where the default is the Finder alone at 1 MB.

The archive is fetched once and checked against the MD5 the Macintosh
Garden page lists.  A URL rots and a checksum does not, so the check is
the part to trust: if the fetch fails, put the file at --sit by hand.

The last step launches MMLog, which reads the system heap whether or not
.MacMount is installed — one instrument, pointed at both machines.
"""
import argparse
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from run import Display, sparse_copy                          # noqa: E402
from hfsvol import make_volume, list_files, run as hrun       # noqa: E402
import panel                                                  # noqa: E402

sys.path.insert(0, os.path.join(REPO, "tools"))
import guard                                                  # noqa: E402
from make_fixtures import build_macbinary                     # noqa: E402

# Where the downloaded archive is kept between runs: a cache, not a run's
# scratch.  A run's own files go in a run directory under .tmp/
# (tools/guard.py).
WORK = os.path.join(REPO, "build", "mountimage")
SIT_MD5 = "d971ba073e2a7e7a87b84f0e351285b1"
# The second is Macintosh Garden's own file repository, over FTP with the
# public credentials it posts, and it replaced an HTTP mirror that began
# answering 403 to every automated client on 2026-09-11
# (tools/get_real_samples.py has the same story about a sample).  The
# file is there — 6331 bytes, checked that day — and what says it is the
# right one is the MD5 below rather than the host.
SIT_URLS = ("https://old.mac.gdn/apps/MountImage_1.2b2.sit",
            "ftp://mirror:mirror@ftp.macintosh.garden/apps/"
            "MountImage_1.2b2.sit")

# Eight, because MountImage 1.2's panel has eight slots.  Its 1.1 ReadMe
# says four — "click on any of the four icons" — and the version that
# shipped shows eight rows, which is the first thing this run measured.
NAMES = tuple("%s Test.image" % c for c in "ABCDEFGH")

# MountImage puts up a Standard File dialog of its OWN: wider, with an
# "allow changes to the disk image" checkbox under the list and a New
# button beside it, so none of panel.py's coordinates apply.  Measured
# off build/mountimage/panel-mountimage-04-standard-file-1.png.
MI_DRIVE = (392, 154)
MI_ROW = (175, 99)

# The "allow changes to the disk image" checkbox under its list,
# measured off the same dialog's other-drive.png.
MI_ALLOW = (114, 259)

# Its "Are you sure you want to unmount this image disk?" alert's Yes:
# ALRT -4045 at (100, 80), Yes at (45, 80, 67, 145) inside it, read
# from the resources.
MI_UNMOUNT_YES = (192, 156)

# The 6.0.8 Finder's File > Eject, the menu's last item: twelve rows of
# 16 below Open's 46 (three of them separators).
FILE_EJECT_6 = (44, 222)

# Its eight rows, in the panel: the first icon and the pitch between
# them, measured off the same run's control-panel photograph.
MI_ICON_X = 213
MI_ICON_Y0 = 149
MI_ICON_PITCH = 20


def fetch_sit(path):
    if os.path.exists(path):
        return path
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for url in SIT_URLS:
        try:
            req = urllib.request.Request(
                url, headers={"User-Agent": "Mozilla/5.0",
                              "Referer": "https://macintoshgarden.org/"})
            data = urllib.request.urlopen(req, timeout=60).read()
        except Exception as exc:                        # noqa: BLE001
            print("mountimage: %s: %s" % (url, exc))
            continue
        got = hashlib.md5(data).hexdigest()
        if got != SIT_MD5:
            print("mountimage: %s is md5 %s, wanted %s" % (url, got, SIT_MD5))
            continue
        with open(path, "wb") as f:
            f.write(data)
        return path
    raise SystemExit("mountimage: could not fetch the archive — put "
                     "MountImage_1.2b2.sit at %s by hand" % path)


def macbinary(sit, out):
    """The cdev, out of the StuffIt archive and into a MacBinary file.

    MountImage is a resource fork and nothing else, so the fork has to
    survive the trip: unar writes it as AppleDouble, and hcopy -m wants
    MacBinary, and this is the twenty lines between them.
    """
    unpacked = os.path.join(os.path.dirname(out), "unpacked")
    shutil.rmtree(unpacked, ignore_errors=True)
    panel.run("unar", "-o", unpacked, sit)
    ad = None
    for name in os.listdir(unpacked):
        if name.endswith(".rsrc"):
            ad = os.path.join(unpacked, name)
    if ad is None:
        raise SystemExit("mountimage: no resource fork in %s" % sit)

    raw = open(ad, "rb").read()
    if raw[:4] != b"\x00\x05\x16\x07":
        raise SystemExit("mountimage: %s is not AppleDouble" % ad)
    entries = {}
    for i in range(struct.unpack_from(">H", raw, 24)[0]):
        eid, off, ln = struct.unpack_from(">III", raw, 26 + i * 12)
        entries[eid] = (off, ln)
    foff, flen = entries[9]                     # Finder info: type, creator
    roff, rlen = entries[2]                     # the resource fork
    finfo = raw[foff:foff + flen]
    with open(out, "wb") as f:
        f.write(build_macbinary("MountImage 1.2b2", b"",
                                ftype=finfo[0:4], creator=finfo[4:8],
                                rsrc=raw[roff:roff + rlen]))
    print("mountimage: %s, type %s creator %s, %d bytes of resource fork"
          % (out, finfo[0:4].decode("mac-roman"),
             finfo[4:8].decode("mac-roman"), rlen))
    return out


def place_images(imgvol, images, names):
    """The images on a volume of their own, typed the way MountImage looks.

    It FILTERS Standard File's list by type and creator: with the files
    copied raw the list came up empty on a volume holding four Disk Copy
    images.  So each one is given Disk Copy 4.2's own dImg/dCpy, which is
    what a real one carries — and which is also the difference being
    measured, since MacMount is shown the same files untyped and reads
    the bytes.
    """
    make_volume(imgvol, 16384, "MMTest", list(zip(images, names)))
    hrun("hmount", imgvol)
    try:
        for name in names:
            hrun("hattrib", "-t", "dImg", "-c", "dCpy", ":" + name)
    finally:
        subprocess.run(["humount", imgvol], capture_output=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mount", type=int, default=0,
                    help="how many of its eight slots to click")
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "dc42_800k.image"))
    ap.add_argument("--sit", default=os.path.join(WORK,
                                                  "MountImage_1.2b2.sit"))
    ap.add_argument("--log-app", default=os.path.join(REPO, "build-mac",
                                                      "MMLog.bin"),
                    help="MMLog, for its system-heap line.  It reads a "
                         "machine with no .MacMount on it, which is what "
                         "this run is")
    ap.add_argument("--work", default=None,
                    help="by default a run directory under .tmp/, its "
                         "images deleted at the end (tools/guard.py)")
    ap.add_argument("--no-prime", dest="prime", action="store_false")
    ap.add_argument("--without", action="store_true",
                    help="do not install MountImage at all: a stock "
                         "System 6 machine with nothing but MMLog on it, "
                         "which is the baseline both mounters are "
                         "measured against")
    ap.add_argument("--reuse-images", action="store_true",
                    help="the copies from the last run are already primed, "
                         "so skip a boot each and use them as they are.  "
                         "Needs that run's --work, run with "
                         "HARNESS_KEEP_IMAGES=1 so its images were kept")
    ap.add_argument("--hold", action="store_true",
                    help="one image: mount, close the panel, read the "
                         "FCBs and volumes from RAM before and after")
    ap.add_argument("--multifinder", action="store_true",
                    help="with --hold: MultiFinder at 4 MB")
    ap.add_argument("--allow-changes", action="store_true",
                    help="with --hold: tick its Standard File checkbox")
    ap.add_argument("--unmount", action="store_true",
                    help="one image: mount, unmount it from the panel, "
                         "close the panel, drag what is left to the Trash")
    ap.add_argument("--eject", action="store_true",
                    help="one image: mount, close the panel, select the "
                         "volume and choose File > Eject")
    args = ap.parse_args()
    if args.unmount or args.eject:
        args.hold = True
    if args.hold:
        args.mount = 1

    if args.reuse_images and not args.work:
        raise SystemExit("mountimage: --reuse-images needs the --work of "
                         "the run that primed them, run with "
                         "HARNESS_KEEP_IMAGES=1")
    work = guard.work_dir(args.work, "mountimage")
    boot = os.path.join(work, "boot.hfv")
    imgvol = os.path.join(work, "images.hfv")
    cdev = macbinary(fetch_sit(args.sit), os.path.join(work,
                                                       "MountImage.bin"))

    names = list(NAMES)[:max(1, args.mount)]
    images = []
    for n in range(len(names)):
        dst = os.path.join(work, "image-%d.image" % (n + 1))
        if not args.reuse_images:
            sparse_copy(args.image, dst)
        images.append(dst)

    mkboot = [sys.executable, os.path.join(HERE, "mkboot.py"),
              os.path.join(panel.VMAC_HOME, "System6.hfv"), boot, "--finder"]
    if not args.hold:
        mkboot += ["--resource", "%s:MMLog" % os.path.abspath(args.log_app)]
    if args.multifinder:
        mf, dah, _ = panel.MF_FILES["6"]
        mkboot += ["--keep", mf, "--keep", dah, "--startup", "MultiFinder"]
    mem = "4M" if args.multifinder else "1M"
    if not args.without:
        mkboot += ["--resource", "%s:System Folder:MountImage" % cdev]
    panel.run(*mkboot)
    place_images(imgvol, images, names)

    if args.prime and not args.reuse_images:
        # The same desktop file our own runs give an image: a System 6
        # Finder will not show a locked volume without one, and every
        # MountImage volume is locked.
        for n, image in enumerate(images):
            panel.prime_desktop_file(boot, image, mem, work, "6",
                                     "prime%d" % (n + 1))
        place_images(imgvol, images, names)
    print("mountimage: %s holds %s" % (imgvol, ", ".join(list_files(imgvol))))

    dpy = None
    proc = None
    try:
        dpy = Display(limit=630)
        proc = guard.spawn([panel.emulator(mem), "-r", panel.rom(),
                            boot, imgvol], limit=600,
                           env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        mac = panel.Mac(dpy, work, "mountimage")
        ram = None
        if args.hold:
            from soak import MacRAM, MEM_BYTES
            ram = MacRAM(panel.child_pid(proc), MEM_BYTES[mem])
            time.sleep(8)
            for _ in range(30):
                if ram.find():
                    break
                time.sleep(1)
            else:
                raise SystemExit("mountimage: the Mac's RAM was not found")
        time.sleep(22)
        mac.shot("desktop", settle=0)

        if not args.without:
            mac.press(14, 10)
            mac.move(20, 40)
            mac.shot("apple-menu", settle=1.0, park=False)
            mac.release(60, panel.CONTROL_PANEL_Y["6"])
            mac.shot("control-panel", settle=4.0)
        # A stripped System Folder holds no control panels at all, so
        # opening the Control Panel on the baseline machine puts up "There
        # are no Control Panel files in the System Folder" and every click
        # after it lands on a modal alert.  There is nothing to open there
        # anyway: the baseline is the machine with nothing installed.

        for n in range(args.mount):
            mac.click(MI_ICON_X, MI_ICON_Y0 + n * MI_ICON_PITCH)
            mac.shot("standard-file-%d" % (n + 1), settle=3.0)
            if n == 0:
                # The dialog opens on the boot volume; the images are on
                # the other one.
                mac.click(*MI_DRIVE)
                mac.shot("other-drive", settle=2.0)
            if args.allow_changes:
                mac.click(*MI_ALLOW)
                mac.shot("allow-changes", settle=1.0)
            # ALWAYS THE FIRST ROW.  MountImage takes a mounted image out
            # of the list, so the row an image is on moves under the
            # pointer as the run goes: picking row n mounted A, then C,
            # and then clicked twice past the end of a two-row list.
            mac.click(*MI_ROW, count=2)
            mac.shot("mounted-%d" % (n + 1), settle=4.0)

        if args.hold:
            report(ram, "mounted, panel open")
        if args.unmount:
            mac.click(MI_ICON_X, MI_ICON_Y0)
            mac.shot("unmount-ask", settle=3.0)
            mac.click(*MI_UNMOUNT_YES)
            mac.shot("unmount-answered", settle=5.0)
            report(ram, "panel's unmount answered Yes")
        if not args.without:
            mac.click(*panel.CLOSE_BOX["6"])
            mac.shot("desktop-after", settle=4.0)
        if args.hold:
            report(ram, "panel closed")
        if args.eject:
            mac.click(*panel.MOUNTED_DISK["6"])
            mac.shot("volume-selected", settle=1.5)
            mac.press(*panel.FILE_MENU["6"])
            mac.move(panel.FILE_MENU["6"][0], FILE_EJECT_6[1])
            mac.shot("file-menu", settle=1.0, park=False)
            mac.release(*FILE_EJECT_6)
            mac.shot("ejected", settle=6.0)
            report(ram, "File > Eject")
            mac.shot("ejected-later", settle=10.0)
        if args.unmount or args.eject:
            mac.drag(panel.MOUNTED_DISK["6"][0], panel.MOUNTED_DISK["6"][1],
                     panel.TRASH["6"][0], panel.TRASH["6"][1])
            mac.shot("trashed", settle=5.0)
            report(ram, "volume dragged to the Trash")
            mac.press(14, 10)
            mac.move(20, 40)
            mac.release(60, panel.CONTROL_PANEL_Y["6"])
            mac.shot("control-panel-again", settle=4.0)
            return
        if args.hold:
            mac.click(*panel.MOUNTED_DISK["6"], count=2)
            mac.shot("volume-window", settle=5.0)
            report(ram, "volume window opened")
            # Shut Down, so the catalog the flags are read from is flushed.
            mac.press(*panel.SPECIAL_MENU["6"])
            mac.move(panel.SPECIAL_MENU["6"][0],
                     panel.SPECIAL_MENU["6"][1] + 30)
            mac.shot("special-menu", settle=1.0, park=False)
            mac.release(*panel.SHUT_DOWN["6"])
            mac.shot("shut-down", settle=8.0)
            return

        # The heap, read by the same application our own runs end with.
        # Launching it under System 6 quits the Finder and leaves the
        # volumes up, which is what makes the number comparable.
        mac.click(*panel.BOOT_DISK, count=2)
        mac.shot("boot-volume", settle=4.0)
        mac.click(*panel.LOG_APP_ICON["6"], count=2)
        mac.shot("heap", settle=10.0)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()
        if args.hold:
            hrun("hmount", imgvol)
            try:
                print(subprocess.run(["hls", "-l"], capture_output=True,
                                     text=True).stdout)
            finally:
                subprocess.run(["humount", imgvol], capture_output=True)
            from hfsvol import file_flags, finder_flags
            print("mountimage: %r filFlags %02x (bit 0 locked), fdFlags %04x"
                  % (names[0], file_flags(imgvol, names[0]),
                     finder_flags(imgvol, names[0])))


def report(ram, where):
    """The open files, each FCB's flags and owning volume, and the volume
    list, out of the emulated RAM."""
    from leaks import fcb_dump
    print("mountimage: %s: CurApName %r, volumes %s" % (
        where, ram.read(0x0911, ram.read(0x0910, 1)[0]).decode("mac_roman"),
        ram.volumes()))
    for ref, (name, raw) in sorted(fcb_dump(ram).items()):
        # fcbFlags at 4 (bit 0 write permission), fcbEOF at 8, fcbVPtr 20.
        print("  %5d %-24s flags %02x eof %d" % (
            ref, name, raw[4], int.from_bytes(raw[8:12], "big")))



if __name__ == "__main__":
    main()
