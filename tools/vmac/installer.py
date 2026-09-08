#!/usr/bin/env python3
"""Drive the MacMount Installer on an emulated Macintosh Plus.

**The machine starts with no MacMount on it**, and that is the whole
point of this run: the boot disk holds a stock System, a Finder and one
application, and what comes out the other end is a control panel in the
System Folder that the machine did not have five minutes earlier.

    tools/vmac/installer.py                # System 6.0.8 at the 1 MB floor
    tools/vmac/installer.py --extfs        # with Apple's disk in the drive

The last step is not a photograph.  A picture of a window saying
"Installed" is a picture of our own program agreeing with itself; what
settles it is reading the boot volume back with `hdir` afterwards and
finding a file of type 'cdev', creator 'MMnt', with a resource fork the
size of the one `make cdev` produced.  A copy that lost the resource fork
would leave a file the Finder draws and the Control Panel cannot open --
the failure a screenshot cannot see.
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from run import Display                                       # noqa: E402
from hfsvol import make_volume, folder_listing                                # noqa: E402
import panel                                                  # noqa: E402

WORK = os.path.join(REPO, "build", "installer")

# The installer's own window, at global {28, 24, 320, 488}
# (mac/mm_installer.r), so its top left plus a local point is a screen
# point.  Rows are 16 pixels from local y=46; the buttons are down the
# right at local x=320..440.
# A package's row is not its index: the dotted divider takes a slot of
# its own after the two MacMounts, as Apple's Installer's does, so the
# three that come off a disk are slots 3, 4 and 5.
ROW = [(24 + 158, 28 + 54 + 16 * (n if n < 2 else n + 1)) for n in range(5)]

# The package indices this file clicks on, in include/macmount.h's order:
# the two MacMounts, Apple's drag module, Apple's File Access, MFS.
PKG_STANDARD, PKG_DRAGGING, PKG_APPLE_DRAG, PKG_FOREIGN, PKG_MFS = range(5)
INSTALL = (24 + 380, 28 + 54)
DONE = (24 + 380, 28 + 266)
# The tick box under the description, which is MacMount's alone: with it
# the panel patches two traps so that files can be dragged onto it, and
# without it the panel patches nothing.



def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--app", default=os.path.join(REPO, "build-mac",
                                                  "MMInstaller.bin"))
    ap.add_argument("--nodrag", action="store_true",
                    help="pick the MacMount row that patches nothing, "
                         "rather than the one this machine is recommended. "
                         "What this run is really checking is that the "
                         "choice of ROW changes which resource is written: "
                         "a list that installed the same file either way "
                         "would pass every other run here")
    ap.add_argument("--extfs", action="store_true",
                    help="put Apple's three File Access files on a second "
                         "volume, so the run can install one of them too")
    ap.add_argument("--work", default=WORK)
    ap.add_argument("--until", default=None, help="stop after this step")
    args = ap.parse_args()

    work = args.work
    os.makedirs(work, exist_ok=True)
    boot = os.path.join(work, "boot.hfv")
    if not os.path.exists(args.app):
        raise SystemExit("installer: no %s -- run `make macapp`" % args.app)

    # A stock System Folder with the Finder and nothing else.  NO
    # MacMount: the installer is carrying it.
    panel.run(sys.executable, os.path.join(HERE, "mkboot.py"),
              os.path.join(panel.VMAC_HOME, "System6.hfv"), boot, "--finder",
              "--resource", "%s:MMInstaller" % os.path.abspath(args.app))

    disks = [boot]
    if args.extfs:
        extfs = []
        for name in panel.EXTFS_FILES:
            host = os.path.join(panel.VMAC_HOME, "extfs", name + ".bin")
            if not os.path.exists(host):
                raise SystemExit("installer: no %s -- run "
                                 "tools/vmac/setup.sh" % host)
            extfs.append((host, name))
        apple = os.path.join(work, "apple.hfv")
        make_volume(apple, 2048, "MMTest", extfs, macbinary=True)
        disks.append(apple)

    dpy = Display()
    proc = None
    ran = []
    try:
        proc = subprocess.Popen([panel.emulator("1M"), "-r", panel.rom()]
                                + disks,
                                env=dpy.env(),
                                stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        mac = panel.Mac(dpy, work, "installer-sys6")

        def boot_step():
            time.sleep(22)
            mac.shot("desktop", settle=0)

        def launch():
            """Open the boot volume, then the installer.

            Launching an application under System 6 quits the Finder,
            which is exactly what an installer expects: it is the one
            program running while it works, and the Finder comes back
            when it quits.
            """
            mac.click(*panel.BOOT_DISK, count=2)
            mac.shot("boot-volume", settle=4.0)
            mac.click(*panel.LOG_APP_ICON["6"], count=2)
            mac.shot("installer", settle=10.0)

        def pick_standard():
            """The row that patches nothing.

            The window opens on whichever row it recommends, which on
            this machine -- System 6, no Drag Manager -- is the one WITH
            the patches.  So this run is the user overriding that, and
            the frame is what the other row says for itself.
            """
            mac.click(*ROW[PKG_STANDARD])
            mac.shot("standard-row", settle=2.0)

        def install_ours():
            """MacMount itself, which is the row the window opens on.

            RETURN rather than the button: the window draws the ring
            round Install, which on a Macintosh is a promise about that
            key, and a promise is a thing to measure.
            """
            mac.key("Return")
            mac.shot("installed", settle=4.0)

        def install_apple():
            """Foreign File Access, which is row FOUR.

            Not row two: MacMount became two rows when the drag sender
            became a choice, and the dotted divider takes a slot of its
            own after them.  ROW[] maps a package to its slot, and this
            is the package index rather than a number counted off a
            screenshot -- which is what stops it moving again the next
            time the list does.
            """
            mac.click(*ROW[PKG_FOREIGN])
            mac.shot("apple-selected", settle=2.0)
            mac.click(*INSTALL)
            mac.shot("apple-installed", settle=6.0)

        def done():
            """Done quits, and the Finder comes back by itself."""
            mac.click(*DONE)
            mac.shot("quit", settle=12.0)

        def again():
            """Launch it a second time, on a machine that now has one.

            The state every returning user sees, and the one that needs
            the size comparison: both rows write a file called MacMount,
            so a list that only asked whether the NAME was there would
            claim both were installed.
            """
            mac.click(*panel.BOOT_DISK, count=2)
            mac.shot("boot-volume-again", settle=4.0)
            mac.click(*panel.LOG_APP_ICON["6"], count=2)
            mac.shot("second-visit", settle=10.0)
            mac.click(*DONE)
            mac.shot("quit-again", settle=12.0)

        def look():
            """The System Folder, with something in it that was not."""
            mac.click(*panel.BOOT_DISK, count=2)
            mac.shot("boot-volume-after", settle=4.0)

        steps = [("boot", boot_step), ("launch", launch),
                 ("install", install_ours)]
        if args.nodrag:
            steps.insert(2, ("pick", pick_standard))
        if args.extfs:
            steps.append(("apple", install_apple))
        steps += [("done", done), ("again", again), ("look", look)]

        for name, step in steps:
            if proc.poll() is not None:
                raise SystemExit("installer: emulator exited early (rc=%s)"
                                 % proc.returncode)
            step()
            ran.append(name)
            if args.until == name:
                break
    finally:
        if proc:
            proc.terminate()
        dpy.close()

    # What a photograph cannot say: that the file has its resource fork.
    #
    # Read off the disk image with none of MacMount involved, and
    # compared against the very file `make cdev` produced rather than
    # against a number written down here -- a copy that lost the fork
    # would leave a file the Finder draws and the Control Panel cannot
    # open, which is the one failure this run exists to catch.
    # Apple's three, against the disk they came from.
    #
    # This check came out of panel.py with the Install button and was
    # nearly lost in the move: a copy that drops the resource fork or the
    # type leaves three files the Finder draws and the system loads
    # nothing out of, which no photograph shows and which the window
    # itself would report as a success.
    #
    # Compared against the SOURCE VOLUME rather than against numbers
    # written down here, so that a disk which lost a file for some other
    # reason cannot quietly pass.
    if "apple" in ran:
        folder = "System Folder"          # System 6; 7 and later use
                                          # Extensions, and installer.py
                                          # has only been run on 6 so far
        want = {}
        for line in folder_listing(apple, ""):
            f = line.split(None, 7)
            if len(f) == 8 and f[0] == "f":
                want[f[7]] = (f[1], f[2], f[3])
        got = {}
        for line in folder_listing(boot, folder):
            f = line.split(None, 7)
            if len(f) == 8 and f[0] == "f":
                got[f[7]] = (f[1], f[2], f[3])
        expect = [n for n in panel.EXTFS_FILES if n in want]
        if len(expect) != 3:
            raise SystemExit("installer: the source volume holds %d of "
                             "Apple's three" % len(expect))
        for name in expect:
            if name not in got:
                raise SystemExit(
                    "installer: %s is not in the %s afterwards -- the "
                    "window said it installed something that is not there"
                    % (name, folder))
            if got[name] != want[name]:
                raise SystemExit(
                    "installer: %s arrived as %s where the source disk has "
                    "%s (type/creator, resource bytes, data bytes).  A copy "
                    "that loses the resource fork or the type installs a "
                    "file the system loads nothing out of."
                    % (name, got[name], want[name]))
        print("installer: %d of Apple's files copied with their forks, "
              "types and creators intact" % len(expect))

    # ONLY WHEN THE RUN GOT TO THE END, and this is not caution for its
    # own sake: the boot volume is written back to the host image when
    # the Finder has had the machine again, and killing the emulator at
    # the install step leaves the file on a volume that was never
    # flushed.  `--until install` then reported "no MacMount in the
    # System Folder" about a machine whose own window said it had
    # installed one, which is the worst kind of red -- a true statement
    # about the host and a false one about the program.
    if "install" in ran and "look" not in ran:
        print("installer: stopped before the volume was flushed, so the "
              "disk is not read back.  What this run has is the window's "
              "own report, which is not the same thing.")
    elif "install" in ran:
        # WHICH panel the tick box asked for, and this is the check that
        # gives the box teeth: the two builds differ by 7472 bytes, so a
        # tick box that did nothing would install the wrong one and be
        # caught here rather than passing quietly.
        want = os.path.getsize(os.path.join(
            REPO, "build", "m68k",
            "MacMount-nodrag.bin" if args.nodrag else "MacMount.bin"))
        found = None
        for line in folder_listing(boot, "System Folder"):
            print("   ", line)
            f = line.split(None, 7)
            if len(f) == 8 and f[0] == "f" and f[7] == "MacMount":
                found = f
        if not found:
            raise SystemExit("installer: no MacMount in the System Folder "
                             "afterwards -- the window said it installed "
                             "something that is not there")
        # Column 2 is the RESOURCE fork and column 3 the data fork --
        # `hdir` prints them in that order, which is the order the Finder
        # thinks in and the opposite of the one a Unix habit expects.
        # Reading the wrong one made a correct install look like a file
        # with nothing in it.
        rsrc = int(found[2])
        print("installer: MacMount is %s, %s bytes of resource fork"
              % (found[1], rsrc))
        if found[1] != "cdev/MMnt":
            raise SystemExit("installer: it arrived as %s, not cdev/MMnt "
                             "-- the Finder will not open that" % found[1])
        # The MacBinary wrapper is 128 bytes of header plus the fork,
        # padded; the fork itself is what has to come through whole.
        # The MacBinary file is the header, the data fork and the
        # resource fork, each padded to 128 bytes.  Ours has no data
        # fork, so what arrived should be the whole file bar the header
        # and the padding.
        if not (want - 256 <= rsrc + 128 <= want + 256):
            raise SystemExit("installer: %d bytes of resource fork against "
                             "a %d-byte MacBinary -- a fork that arrived "
                             "short is a control panel that does not open"
                             % (rsrc, want))
        print("installer: the control panel arrived whole, and it is the "
              "%s build" % ("no-patches" if args.nodrag else "ordinary"))


if __name__ == "__main__":
    main()
