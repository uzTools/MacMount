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
# its own after the CARRIED packages, as Apple's Installer's does, so
# the two that come off a disk are slots 4 and 5.
#
# CARRIED is the thing to count, and it is FOUR now -- CD File Access
# and then MFS File Access joined the two MacMounts above the line.  The
# installer derives this (divider_slot in mac/mm_installer.c); here it is
# written down, and a run that clicks the wrong row is how the two are
# found to disagree.  It has been wrong once already, which is what the
# assertion under ROW is for.
CARRIED = 4
ROW = [(24 + 158, 28 + 54 + 16 * (n if n < CARRIED else n + 1))
       for n in range(5)]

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

# The package indices this file clicks on, IN include/macmount.h's ORDER
# and not in any order of this file's own: the two MacMounts, CD File
# Access, MFS File Access, then Apple's drag module.
#
# The order is the table's and it has moved twice.  Apple's File Access
# left it entirely (decision 49: nothing installs it, and installing CD
# File Access moves it aside instead), and MFS File Access crossed the
# divider when it became carried.  A stale copy here clicks a row that
# looks plausible and installs the wrong package, which every photograph
# of the run would agree with -- so both are read back out of
# include/macmount.h at startup rather than trusted.
PKG_STANDARD, PKG_DRAGGING, PKG_CDFA, PKG_MFS, PKG_APPLE_DRAG = range(5)


def check_row_order():
    """The table decides the rows, so read it rather than believe this.

    MMPackage's order and mm_pkg_is_carried's membership are what
    divider_slot() counts on the machine; the two constants above are a
    copy, and a copy that has gone stale clicks a row that looks
    plausible and installs the wrong package.  Both have gone stale
    once.
    """
    hdr = open(os.path.join(REPO, "include", "macmount.h")).read()
    body = hdr.split("typedef enum {\n    kMMPkgMacMount = 0,")[1]
    body = body.split("} MMPackage;")[0]
    order = ["kMMPkgMacMount"] + [ln.strip().rstrip(",")
                                  for ln in body.splitlines()
                                  if ln.strip().startswith("kMMPkg")]
    order = [n for n in order if n != "kMMPkgCount"]
    want = ["kMMPkgMacMount", "kMMPkgMacMountDrag", "kMMPkgCDFileAccess",
            "kMMPkgMFSFileAccess", "kMMPkgDragAndDrop"]
    if order != want:
        raise SystemExit(
            "installer: include/macmount.h lists the packages as %s, and "
            "this file's PKG_* constants say %s.  Fix the constants and "
            "CARRIED before running, or the clicks land on the wrong "
            "rows." % (order, want))

    carried = hdr.count("kMMPkg")  # cheap guard only; the real one is below
    del carried
    src = open(os.path.join(REPO, "src", "mm_text.c")).read()
    fn = src.split("int mm_pkg_is_carried(uint16_t pkg)")[1].split("}")[0]
    n = 2 + fn.count("|| pkg ==")          # the two panels, plus each case
    if n != CARRIED:
        raise SystemExit(
            "installer: mm_pkg_is_carried names %d carried packages and "
            "CARRIED here is %d -- the dotted divider is drawn after the "
            "carried ones, so every row under it would be off by %d"
            % (n, CARRIED, n - CARRIED))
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
                    help="INSTALL Apple's three File Access files on the "
                         "boot disk, so that a run has something to move "
                         "aside -- or, with --mfs and not --cdfa, "
                         "something that must be LEFT ALONE. It sets the "
                         "machine up and installs nothing by itself; "
                         "--cdfa is what presses the button.")
    ap.add_argument("--cdfa", action="store_true",
                    help="install CD File Access too, on a machine that may "
                         "have none of Apple's: the run then has to say "
                         "\"Apple's files were not found\" rather than "
                         "claiming a move")
    ap.add_argument("--mfs", action="store_true",
                    help="install MFS File Access as well, which is "
                         "carried and displaces nothing: with --extfs it "
                         "is the run that says Apple's files are left "
                         "alone by a package that has no business moving "
                         "them")
    ap.add_argument("--put-back", action="store_true",
                    help="and press the button again, which is retitled Put "
                         "Back once ours is in: ours out, Apple's back")
    ap.add_argument("--system", default="6", choices=sorted(panel.SYSTEMS),
                    help="which System to install onto.  6 is the floor "
                         "and the only one this had ever run on; 7 is "
                         "where _FindFolder answers and the Control "
                         "Panels folder branch executes at all")
    ap.add_argument("--work", default=WORK)
    ap.add_argument("--until", default=None, help="stop after this step")
    args = ap.parse_args()

    check_row_order()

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
    # Apple's three, INSTALLED rather than offered on a second disk.
    #
    # They used to arrive on a volume so that a row could copy them in.
    # There is no such row now (decision 49), and what the run needs them
    # for is the opposite: something for the CD File Access install to
    # MOVE.  So they go where panel.py --extfs puts them, which is where
    # the Start Manager would have loaded them from.
    if args.extfs:
        folder = panel.EXTFS_FOLDER[args.system]
        for name in panel.EXTFS_FILES:
            host = os.path.join(panel.VMAC_HOME, "extfs", name + ".bin")
            if not os.path.exists(host):
                raise SystemExit("installer: no %s -- run "
                                 "tools/vmac/setup.sh" % host)
            mkboot.append("--resource")
            mkboot.append("%s:%s:%s" % (host, folder, name))
    panel.run(*mkboot)

    disks = [boot]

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

        def install_cdfa():
            """CD File Access, which is the row above the divider.

            ROW[] maps a package to its slot, and this is the package
            index rather than a number counted off a screenshot -- which
            is what stops it moving again the next time the list does.

            **The photograph before the click is the one that matters**,
            because the facts line has to say what will happen to Apple's
            files BEFORE it happens: "will be moved" on a machine that
            has them, "were not found" on one that has not, and the whole
            reason --extfs exists now is to run the first of those.
            """
            mac.click(*ROW[PKG_CDFA])
            mac.shot("cdfa-selected", settle=2.0)
            mac.click(*INSTALL)
            mac.shot("cdfa-installed", settle=6.0)

        def install_mfs():
            """MFS File Access, which is carried and displaces NOTHING.

            The row exists to prove a negative, and it is the negative
            that was wrong in code: "carried and not the panel" caught
            this package too, so installing it moved Apple's CD
            translator into Extensions (Disabled) and said so in a
            sentence about a package the user had not selected.

            So the photograph before the click has to show a facts line
            with no mention of Apple's in it, and the disk afterwards has
            to show Apple's three exactly where they were.
            """
            mac.click(*ROW[PKG_MFS])
            mac.shot("mfs-selected", settle=2.0)
            mac.click(*INSTALL)
            mac.shot("mfs-installed", settle=6.0)

        def put_back():
            """And the reverse, on the same row and the same button.

            The button is retitled by now -- chooser_act says PutBack
            once ours is installed -- so this clicks the same pixels and
            gets the opposite action, which is the thing to photograph.
            """
            mac.click(*ROW[PKG_CDFA])
            mac.shot("cdfa-installed-row", settle=2.0)
            mac.click(*INSTALL)
            mac.shot("cdfa-put-back", settle=6.0)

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
        if args.cdfa:
            steps.append(("cdfa", install_cdfa))
        if args.mfs:
            steps.append(("mfs", install_mfs))
        if args.put_back:
            steps.append(("putback", put_back))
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
    # ---- CD File Access, and the step that is not a copy ----
    #
    # A photograph of a window saying "Installed" is this program
    # agreeing with itself.  What settles it is reading the disk back:
    # our file where extensions go, with the resource fork the pinned
    # artifact has, and **Apple's three no longer where the Start Manager
    # would load them from**.
    #
    # The second half is the one that matters.  An installer that copied
    # the file in and left Apple's alone would leave a machine that boots,
    # mounts discs and lists them perfectly -- using Apple's, while ours
    # sits resident and orphaned -- and every photograph of that run looks
    # exactly like a success.
    # Skipped when Put Back ran, because it took the file out again on
    # purpose: asserting the install afterwards would be asserting that
    # the reverse did not work.
    if "cdfa" in ran and "putback" not in ran and "shutdown" in ran:
        folder   = panel.EXTFS_FOLDER[args.system]
        disabled = "System Folder:Extensions (Disabled)"

        def by_name(vol, where):
            out = {}
            for line in folder_listing(vol, where):
                f = line.split(None, 7)
                if len(f) == 8 and f[0] == "f":
                    out[f[7]] = (f[1], f[2], f[3])
            return out

        here = by_name(boot, folder)
        if "CD File Access" not in here:
            raise SystemExit(
                "installer: CD File Access is not in the %s afterwards -- "
                "the window said it installed something that is not there"
                % folder)

        # Against the pinned artifact's own MacBinary header rather than
        # a number written here: a copy that lost the resource fork
        # leaves a file the Finder draws and the Start Manager loads
        # nothing out of, which no photograph shows.
        with open(os.path.join(REPO, "vendor", "CDFileAccess.bin"),
                  "rb") as f:
            head = f.read(128)
        want_rsrc = int.from_bytes(head[87:91], "big")
        got_rsrc = int(here["CD File Access"][1])
        if got_rsrc != want_rsrc:
            raise SystemExit(
                "installer: CD File Access arrived with %d resource bytes "
                "where vendor/CDFileAccess.bin has %d.  A copy that loses "
                "the fork installs a file the system loads nothing out of."
                % (got_rsrc, want_rsrc))

        if args.extfs:
            # THE MOVE.  Apple's three went onto this disk before it
            # booted, so all three were there; every one of them has to
            # be somewhere else now, and in the right somewhere else.
            left = [n for n in panel.EXTFS_FILES if n in here]
            if left:
                raise SystemExit(
                    "installer: %s still in the %s -- Apple's loads after "
                    "ours in catalog order, so this machine would boot, "
                    "mount discs and use Apple's while ours does nothing"
                    % (", ".join(left), folder))
            moved = by_name(boot, disabled)
            missing = [n for n in panel.EXTFS_FILES if n not in moved]
            if missing:
                raise SystemExit(
                    "installer: %s is in neither the %s nor %s -- a move "
                    "that lost somebody else's file is worse than one that "
                    "did not happen"
                    % (", ".join(missing), folder, disabled))
            print("installer: CD File Access installed with its fork, and "
                  "Apple's three are in %s" % disabled)
        else:
            # The other sentence, and it has to be reachable: a machine
            # with none of Apple's must not be told anything was moved.
            # ASKED OF THE PARENT'S LISTING, not by listing the folder
            # itself.  hdir on a directory that is not there returns
            # nothing and does not fail, which is the same answer it
            # gives for a directory that is there and empty -- so the
            # obvious check cannot tell "never created" from "created and
            # emptied", and it went red against a machine that had done
            # exactly the right thing.  A `d` line in the System Folder
            # is unambiguous.
            sysfolder = folder_listing(boot, "System Folder")
            made = [l for l in sysfolder
                    if l.split(None, 1)[0] == "d"
                    and l.rstrip().endswith("Extensions (Disabled)")]
            if made:
                raise SystemExit(
                    "installer: %s was created on a machine that had none "
                    "of Apple's files -- an empty folder in somebody's "
                    "System Folder for no reason" % disabled)
            print("installer: CD File Access installed with its fork, and "
                  "nothing of Apple's was moved")

    # ---- MFS File Access, which must have touched nothing of Apple's --
    #
    # A negative, read off the disk: the file is in, and Apple's three
    # are exactly where they were put before the machine booted.
    if "mfs" in ran and "shutdown" in ran:
        folder   = panel.EXTFS_FOLDER[args.system]
        disabled = "System Folder:Extensions (Disabled)"
        here = {}
        for line in folder_listing(boot, folder):
            f = line.split(None, 7)
            if len(f) == 8 and f[0] == "f":
                here[f[7]] = (f[1], f[2], f[3])
        if "MFS File Access" not in here:
            raise SystemExit("installer: MFS File Access is not in the %s "
                             "afterwards" % folder)
        if args.extfs and "cdfa" not in ran:
            missing = [n for n in panel.EXTFS_FILES if n not in here]
            if missing:
                raise SystemExit(
                    "installer: installing MFS File Access moved %s out of "
                    "the %s -- it displaces nothing, and a user who asked "
                    "to read MFS floppies has just lost CD-ROM support"
                    % (", ".join(missing), folder))
            sysfolder = folder_listing(boot, "System Folder")
            made = [l for l in sysfolder
                    if l.split(None, 1)[0] == "d"
                    and l.rstrip().endswith("Extensions (Disabled)")]
            if made:
                raise SystemExit(
                    "installer: installing MFS File Access created %s -- "
                    "it has no files to put in it" % disabled)
            print("installer: MFS File Access installed, and Apple's three "
                  "are untouched in the %s" % folder)
        else:
            print("installer: MFS File Access installed")

    # ---- and the way back ----
    if "putback" in ran and "shutdown" in ran:
        folder   = panel.EXTFS_FOLDER[args.system]
        disabled = "System Folder:Extensions (Disabled)"
        here = {}
        for line in folder_listing(boot, folder):
            f = line.split(None, 7)
            if len(f) == 8 and f[0] == "f":
                here[f[7]] = (f[1], f[2], f[3])
        if "CD File Access" in here:
            raise SystemExit("installer: Put Back left CD File Access in "
                             "the %s" % folder)
        if args.extfs:
            back = [n for n in panel.EXTFS_FILES if n in here]
            if len(back) != 3:
                raise SystemExit(
                    "installer: Put Back returned %d of Apple's three to "
                    "the %s -- the way out has to be as complete as the "
                    "way in" % (len(back), folder))
            print("installer: Put Back removed ours and returned Apple's "
                  "three to the %s" % folder)
        else:
            print("installer: Put Back removed CD File Access")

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
