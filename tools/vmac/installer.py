#!/usr/bin/env python3
"""Drive the MacMount Installer on an emulated Macintosh Plus.

**The machine starts with no MacMount on it**, and that is the whole
point of this run: the boot disk holds a stock System, a Finder and one
application, and what comes out the other end is a control panel in the
System Folder that the machine did not have five minutes earlier.

    tools/vmac/installer.py                # System 6.0.8 at the 1 MB floor
    tools/vmac/installer.py --extfs        # with Apple's disk in the drive
    tools/vmac/installer.py --system 7     # where _FindFolder answers

**The system is not a detail here, it is the other branch.**
install_destination asks whether _FindFolder is there and puts a control
panel in the Control Panels folder where it is; System 6 has not got the
call, so every run before --system existed took the other path and left
MacMount loose in the System Folder -- right there, and wrong everywhere
else.  So a run on 7 is not the same run on a newer machine: it is the
first execution of that branch, and what it has to prove is where the
file LANDED rather than that a window said something.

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

# The installer's icon in the boot volume's window, which is not the same
# place on two Finders: System 6 lays the root window out in icon view
# from the top left, System 7 opens a window along the bottom with the
# items in a row.  Both are read off a photograph -- the step shoots the
# window before it clicks -- and neither is panel.LOG_APP_ICON's, because
# that disk carries MMLog and a cdev as well and the Finder arranges what
# it is given.
APP_ICON = {"4": (172, 104), "6": (108, 104), "7": (415, 310),
            "7.5": (36, 190)}

# Where the installer is expected to have PUT things, per system, and the
# whole point of running this on more than one: ours goes to the Control
# Panels folder where _FindFolder answers and to the System Folder where
# it does not.  Apple's files go to Extensions on the same test, which is
# panel.EXTFS_FOLDER and is not restated here.
# WHICH build of the panel this machine is recommended, which is
# mm_pkg_recommended() off old_finder() in mac/mm_installer.c and not a
# version test: the dragging build is recommended where the system has no
# Drag Manager of its own AND no Process Manager, because those are the
# Finders its two trap patches were measured against.  System 4.1 and
# 6.0.8 have neither; 7.0.1 has the Process Manager, so ours would be
# patching a Finder nobody measured and Apple's module is the answer
# there; 7.5.3 has a Drag Manager outright.
#
# It decides which row the window OPENS on, so it decides which file a
# run that presses Return installs -- and checking the size of what
# landed is what stops a list that installed the same file either way
# from passing (decision 43).
RECOMMENDS_DRAG = {"4": True, "6": True, "7": False, "7.5": False}

# The close box of the boot volume's own window, which `look` opens.
#
# It is closed again because the window state is SAVED WITH THE DISK, and
# the disk is handed to panel.py --reuse-boot afterwards: a System 7
# Finder opens that window along the bottom of the screen, exactly over
# where the Trash is (panel.TRASH), so a run that drags a volume to the
# Trash drops it into the window instead and gets "An item named 'Test
# Volume' already exists in this location" -- which is what happened the
# first time these two runs were put end to end.
#
# Measured off panel-installer-sys*-09-boot-volume-after.png, where the
# box is 10 pixels square in the title bar's left end.
BOOT_VOL_CLOSE = {"6": (28, 53), "7": (140, 260)}

CDEV_FOLDER = {"4": "System Folder",
               "6": "System Folder",
               "7": "System Folder:Control Panels",
               "7.5": "System Folder:Control Panels"}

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
    ap.add_argument("--system", default="6", choices=sorted(panel.SYSTEMS),
                    help="which System to install onto.  6 is the floor "
                         "and the only one this had ever run on; 7 is "
                         "where _FindFolder answers and the Control "
                         "Panels folder branch executes at all")
    ap.add_argument("--work", default=WORK)
    ap.add_argument("--until", default=None, help="stop after this step")
    args = ap.parse_args()

    work = args.work
    os.makedirs(work, exist_ok=True)
    boot = os.path.join(work, "boot.hfv")
    stock, mem = panel.SYSTEMS[args.system]
    if not os.path.exists(args.app):
        raise SystemExit("installer: no %s -- run `make macapp`" % args.app)

    # A stock System Folder with the Finder and nothing else.  NO
    # MacMount: the installer is carrying it.
    mkboot = [sys.executable, os.path.join(HERE, "mkboot.py"),
              os.path.join(panel.VMAC_HOME, stock), boot, "--finder",
              "--resource", "%s:MMInstaller" % os.path.abspath(args.app)]
    # System 6 boots from the Finder and the System file alone; 7 does
    # not, and a disk stripped to those two hangs before the desktop.
    if args.system not in ("4", "6"):
        mkboot.append("--keep-extras")
    panel.run(*mkboot)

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
        proc = subprocess.Popen([panel.emulator(mem), "-r", panel.rom()]
                                + disks,
                                env=dpy.env(),
                                stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL)
        mac = panel.Mac(dpy, work, "installer-sys%s" % args.system)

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
            mac.click(*APP_ICON[args.system], count=2)
            mac.shot("installer", settle=10.0)

        def pick_standard():
            """The row that patches nothing.

            The window opens on whichever row it recommends, which on a
            System 6 machine is the one WITH the patches -- so there this
            run is the user overriding that, and the frame is what the
            other row says for itself.  Where the recommendation is
            already this row it is a click on the selection, which is
            worth keeping rather than skipping: the run then says that
            clicking the recommended row installs what opening on it
            installs.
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
            mac.click(*APP_ICON[args.system], count=2)
            mac.shot("second-visit", settle=10.0)
            mac.click(*DONE)
            mac.shot("quit-again", settle=12.0)

        def look():
            """The System Folder, with something in it that was not.

            The window is closed again afterwards, because the Finder
            saves which windows were open with the volume and the next
            thing to boot this disk inherits it -- see BOOT_VOL_CLOSE.
            """
            mac.click(*panel.BOOT_DISK, count=2)
            mac.shot("boot-volume-after", settle=4.0)
            if args.system in BOOT_VOL_CLOSE:
                mac.click(*BOOT_VOL_CLOSE[args.system])
                mac.shot("boot-volume-closed", settle=2.0)

        def shutdown():
            """Special -> Shut Down, which is what FLUSHES the volume.

            Found by running this on System 7 for the first time: the
            window said "Installed. Restart to use it.", and the disk
            image afterwards had no MacMount in the Control Panels folder
            and that folder's modification date untouched.  Nothing was
            wrong with the install.  What a run leaves in the host's
            image is only what was written back, Shut Down is what ejects
            the disks and therefore closes them, and terminating the
            emulator instead loses whatever the System still had in hand.

            panel.py learnt this once already and says so where MMLog
            saves its log -- the text was in the image and the catalog
            entry was not.  Here it cost a red that read as "the window
            said it installed something that is not there", which is the
            worst shape of wrong: a true statement about the host image
            and a false one about the program.

            System 6 reached the end without it, which is why it was
            never noticed.  It is done on every system now, because
            "this Finder happens to flush sooner" is not a thing to rely
            on and the run is 20 seconds longer.
            """
            mac.press(*panel.SPECIAL_MENU[args.system])
            mac.move(panel.SPECIAL_MENU[args.system][0],
                     panel.SPECIAL_MENU[args.system][1] + 30)
            mac.shot("special-menu", settle=1.0, park=False)
            mac.release(*panel.SHUT_DOWN[args.system])
            mac.shot("shut-down", settle=6.0)
            panel.await_shutdown(dpy, work)

        steps = [("boot", boot_step), ("launch", launch),
                 ("install", install_ours)]
        if args.nodrag:
            steps.insert(2, ("pick", pick_standard))
        if args.extfs:
            steps.append(("apple", install_apple))
        steps += [("done", done), ("again", again), ("look", look),
                  ("shutdown", shutdown)]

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
    # Only when the volume was flushed, for the same reason as below: an
    # unflushed catalog says Apple's files are not there either.
    if "apple" in ran and "shutdown" in ran:
        # Apple's files go where extensions go, which is the Extensions
        # folder where _FindFolder answers and the System Folder itself
        # where it does not.  panel.EXTFS_FOLDER is the same table
        # panel.py puts them at by hand, so a disagreement between the
        # two is a disagreement about the system rather than about us.
        folder = panel.EXTFS_FOLDER[args.system]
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
    if "install" in ran and "shutdown" not in ran:
        print("installer: stopped before Shut Down, so the volume was "
              "never flushed and the disk is not read back.  What this "
              "run has is the window's own report, which is not the same "
              "thing.")
    elif "install" in ran:
        # WHICH panel the tick box asked for, and this is the check that
        # gives the box teeth: the two builds differ by 7472 bytes, so a
        # tick box that did nothing would install the wrong one and be
        # caught here rather than passing quietly.
        # What the run asked for: the recommended build, unless --nodrag
        # overrode it.  Hard-coding the dragging build here is what made
        # the first System 7 run red -- correctly installed, measured
        # against System 6's answer.
        drag = RECOMMENDS_DRAG[args.system] and not args.nodrag
        want = os.path.getsize(os.path.join(
            REPO, "build", "m68k",
            "MacMount.bin" if drag else "MacMount-nodrag.bin"))
        found = None
        where = CDEV_FOLDER[args.system]
        for line in folder_listing(boot, where):
            print("   ", line)
            f = line.split(None, 7)
            if len(f) == 8 and f[0] == "f" and f[7] == "MacMount":
                found = f
        if not found:
            raise SystemExit("installer: no MacMount in %s afterwards -- "
                             "the window said it installed something that "
                             "is not there" % where)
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
        print("installer: the control panel arrived whole in %s, and it "
              "is the %s build" % (where, "dragging" if drag
                                   else "no-patches"))


if __name__ == "__main__":
    main()
