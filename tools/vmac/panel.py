#!/usr/bin/env python3
"""panel.py — drive the MacMount control panel on an emulated Macintosh Plus.

MMProbe answers questions about the map by drawing numbers on a screen with
no Finder on it. The panel cannot be tested that way: what it is for is
being clicked on, and what it has to produce is a volume on somebody's
desktop. So this boots the ordinary way — Finder, desktop, Control Panel —
installs MacMount in the System Folder, and works the mouse.

    tools/vmac/panel.py                        # the whole sequence
    tools/vmac/panel.py --until choose         # stop part-way
    tools/vmac/panel.py --system 7

Every step photographs the screen afterwards, into build/vmac/panel-NN-*.png,
because a click that lands in the wrong place produces a plausible-looking
screen rather than an error and the only way to know is to look.

The System Folder is stripped to System and Finder as usual, which has a
second effect worth relying on here: MacMount ends up the only control panel
on the disk, so the Control Panel opens with it already selected and there is
no icon list to scroll.
"""
import argparse
import os
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

from run import Display                                    # noqa: E402

VMAC_HOME = os.environ.get("MM_VMAC_HOME", os.path.join(REPO, "vmac"))

IMAGE_VOLUME = "MMTest"
IMAGE_NAME = "Test.img"

# The stock system images setup.sh fetches, and the memory each one runs
# in by default.  System 6 gets 1 MB because that is the floor target
# CLAUDE.md names and there is no reason for a control panel to be tested
# anywhere else; System 7 will not boot in 1 MB at all.
SYSTEMS = {
    "6": ("System6.hfv", "1M"),
    "7": ("System7.hfv", "4M"),
}


def run(*args, **kw):
    r = subprocess.run(args, capture_output=True, text=True,
                       errors="surrogateescape", **kw)
    if r.returncode != 0:
        raise SystemExit("panel: %s failed: %s"
                         % (args[0], (r.stderr or r.stdout).strip()))
    return r.stdout


def prime_desktop_file(boot, image, mem, work, system):
    """Let the Finder put a Desktop file on the image, once, in advance.

    Not a workaround for anything of ours.  A System 6 Finder that meets a
    volume with no Desktop file tries to create one, and on a read-only
    volume it cannot: it says "please unlock the disk and try again" and
    puts the volume away again.  It does that to a real locked floppy in
    the same state, and MacMount mounts read-only by default (decision 1),
    so every hand-made image hits it.

    An image made from an actual disk has a Desktop file already.  The
    fixtures do not, because they are written byte by byte by
    tools/make_fixtures.py — so this hands the image to the emulator as an
    ordinary writable floppy for one boot, and lets the Finder make one the
    way it would have been made in the first place.

    That the volume then stays mounted is the measurement: it is what says
    the Finder's alert was about the Desktop file and not about anything
    MacMount presents.
    """
    dpy = Display()
    proc = None
    try:
        proc = subprocess.Popen([emulator(mem), "-r", rom(), boot, image],
                                env=dpy.env(), stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL, start_new_session=True)
        mac = Mac(dpy, work, "prime")
        time.sleep(24)
        mac.shot("desktop", settle=0)

        # And then put the disk away, which is the whole difficulty here.
        # A volume that is still mounted when the emulator stops has its
        # "unmounted cleanly" bit clear, and the next Finder to see it
        # offers to repair it — on a read-only volume, unsuccessfully, and
        # then the Desktop file alert arrives anyway.  Priming has to end
        # with a proper unmount or it makes matters worse.
        # Dragged to the Trash rather than ejected: Eject leaves the
        # volume mounted and offline, which is the state decision 18 is
        # about and which flushes nothing.  The Trash is a full unmount,
        # and a full unmount is the entire point of doing this.
        mac.drag(PRIMED_DISK[0], PRIMED_DISK[1],
                 TRASH[system][0], TRASH[system][1])
        mac.shot("put-away", settle=4.0)
    finally:
        if proc and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        dpy.close()


# The second disk icon on the desktop, and the Trash.  Both read off the
# photographs; the two systems do not put the Trash in the same place.
PRIMED_DISK = (470, 108)
TRASH = {"6": (478, 312), "7": (463, 300)}


def emulator(mem):
    return os.path.join(VMAC_HOME, "mv-%s" % mem, "minivmac")


def rom():
    return os.path.join(VMAC_HOME, "vMac.ROM")


def make_image_volume(image, out, kb):
    with open(out, "wb") as f:
        f.truncate(kb * 1024)
    run("hformat", "-l", IMAGE_VOLUME, out)
    run("hmount", out)
    try:
        run("hcopy", "-r", image, ":" + IMAGE_NAME)
    finally:
        subprocess.run(["humount", out], capture_output=True)


class Mac:
    """The emulated Macintosh, as something to point at and click on.

    Coordinates are Macintosh screen coordinates — 512 x 342, origin at the
    top left under the menu bar's own origin — and are translated to the
    root window here. Nothing above this class knows where the emulator
    window landed inside the X root, which is not knowable in advance
    because there is no window manager.
    """

    def __init__(self, dpy, out_dir, tag):
        self.dpy = dpy
        self.out_dir = out_dir
        self.tag = tag
        self.n = 0
        self.win = None

    def _window(self):
        if self.win is None:
            self.win = self.dpy.window()
            if not self.win:
                raise SystemExit("panel: the emulator window never appeared")
        return self.win

    def move(self, x, y):
        subprocess.run(["xdotool", "mousemove", "--window", self._window(),
                        str(x), str(y)], env=self.dpy.env(),
                       capture_output=True)

    def press(self, x, y):
        """Press and hold.

        A Macintosh menu is not a click: it opens on the press, tracks the
        mouse while the button is down, and chooses on the release.  A
        press-and-release in one place opens the menu and closes it again,
        which photographs as a desktop with nothing wrong with it.
        """
        self.move(x, y)
        time.sleep(0.2)
        subprocess.run(["xdotool", "mousedown", "1"], env=self.dpy.env(),
                       capture_output=True)
        time.sleep(0.2)

    def release(self, x=None, y=None):
        if x is not None:
            self.move(x, y)
            time.sleep(0.3)
        subprocess.run(["xdotool", "mouseup", "1"], env=self.dpy.env(),
                       capture_output=True)
        time.sleep(0.2)

    def drag(self, x1, y1, x2, y2):
        """Press on one thing and let go over another.

        In several steps rather than one jump: the Finder tracks the drag
        and decides what is underneath from where the mouse actually goes,
        and a pointer that teleports can arrive before it has noticed the
        button is down.
        """
        self.press(x1, y1)
        steps = 8
        for i in range(1, steps + 1):
            self.move(x1 + (x2 - x1) * i // steps,
                      y1 + (y2 - y1) * i // steps)
            time.sleep(0.08)
        self.release()

    def click(self, x, y, count=1):
        self.move(x, y)
        # A pause between press and release, and between the two clicks of a
        # double click.  Mini vMac samples the host mouse once per emulated
        # frame; a click delivered faster than that is a click the Mac never
        # sees, and it looks exactly like a click that missed.
        for i in range(count):
            if i:
                time.sleep(0.12)
            subprocess.run(["xdotool", "mousedown", "1"], env=self.dpy.env(),
                           capture_output=True)
            time.sleep(0.12)
            subprocess.run(["xdotool", "mouseup", "1"], env=self.dpy.env(),
                           capture_output=True)

    def park(self):
        """Get the pointer out of the way before photographing.

        Mini vMac draws the Mac cursor from the host pointer, and the
        cursor's saved background stamps the desktop pattern over whatever
        it was covering.  A cursor left on a dialog item is a hole in the
        evidence.
        """
        self.move(500, 330)
        time.sleep(0.4)

    def shot(self, name, settle=1.5, park=True):
        time.sleep(settle)
        if park:
            self.park()
        self.n += 1
        path = os.path.join(self.out_dir,
                            "panel-%s-%02d-%s.png" % (self.tag, self.n, name))
        if not self.dpy.screenshot(path):
            raise SystemExit("panel: could not photograph the screen")
        print("panel: %s" % path)
        return path


# The sequence, as (name, function) pairs so that --until can stop anywhere
# and every stopping point still leaves a photograph behind.
def sequence(mac, system):
    def boot():
        # The Finder has to finish drawing the desktop and both volumes
        # before anything is clickable.
        time.sleep(22)
        mac.shot("desktop", settle=0)

    def apple_menu():
        # The Apple menu, then Control Panel in it.  Under System 6 the desk
        # accessories are in the System file and appear in alphabetical
        # order, so the position is a property of the stock image rather
        # than of anything MacMount does — which is why it is photographed
        # rather than trusted.
        mac.press(14, 10)
        mac.move(20, 40)
        mac.shot("apple-menu", settle=1.0, park=False)

    def control_panel():
        mac.release(60, CONTROL_PANEL_Y[system])
        if system == "6":
            # The Control Panel is one window with a list down the side,
            # and MacMount is the only panel on the disk, so it opens
            # already selected.
            mac.shot("control-panel", settle=4.0)
            return
        # System 7 turned the list into a folder of files, so the panel
        # is opened by opening a file, and it gets a window of its own.
        mac.shot("control-panels-folder", settle=4.0)
        mac.click(*CDEV_ICON[system], count=2)
        mac.shot("control-panel", settle=5.0)

    def choose():
        mac.click(*CHOOSE_BTN[system])
        mac.shot("standard-file", settle=2.5)

    def pick_drive():
        # Standard File opens somewhere else; the image is on a volume of
        # its own.  System 6 has a Drive button that cycles through them;
        # System 7 replaced it with Desktop, which lists them all and needs
        # one more click to go into the one wanted.
        mac.click(*DRIVE_BTN[system])
        mac.shot("other-drive", settle=1.5)
        if system != "6":
            mac.click(*DESKTOP_VOLUME[system], count=2)
            mac.shot("image-volume", settle=2.0)

    def pick_file():
        mac.click(*IMAGE_ROW[system], count=2)
        mac.shot("chosen", settle=3.0)

    def mount():
        mac.click(*MOUNT_BTN[system])
        mac.shot("mounted", settle=3.0)

    def desktop():
        # Close the Control Panel and look at the desktop: a mounted volume
        # is a thing with an icon on it, and that is the only place the
        # claim can actually be checked.
        mac.click(*CLOSE_BOX[system])
        mac.shot("volume-on-desktop", settle=3.0)

    def open_volume():
        """Open the mounted volume in the Finder.

        The strongest thing this sequence can show.  Everything the Finder
        draws in that window it read through .MacMount, out of a file on
        another disk, at device offsets composed before the volume
        existed — and it does not know that.
        """
        mac.click(*MOUNTED_DISK[system], count=2)
        mac.shot("volume-window", settle=4.0)

    def reopen():
        """Open the panel again, from nothing.

        This is the question a cdev cannot answer by remembering: the code
        resource was thrown away when the panel closed, and its resource
        file — the one holding the DRVR — was closed with it.  So this
        checks two things at once.  That the panel finds the mount it no
        longer has any record of, by asking the drive queue.  And that
        .MacMount survived its resource file being closed, which it only
        does because mm_mac_open_driver detached it; without that, the
        unit table points at freed memory and the next read stops the
        machine.
        """
        mac.press(14, 10)
        mac.move(20, 40)
        mac.release(60, CONTROL_PANEL_Y[system])
        mac.shot("reopened", settle=4.0)

    def unmount():
        """Unmount while the Finder still has the volume's window open.

        Expected to be refused, and that is the point: the Finder holds
        the volume's desktop file open, so UnmountVol says fBsyErr and
        decision 18 says report it rather than half-tearing-down.  The
        volume is still there afterwards, which is the whole difference.
        """
        mac.click(*UNMOUNT_BTN[system])
        mac.shot("unmount-busy", settle=3.0)

    def trash():
        """Unmount the way decision 16 says the volume should be unmounted.

        Dragging to the Trash is the gesture MountImage had, and it is the
        one that works while the Finder is running: the Finder releases
        its own hold on the volume and then calls the driver's eject,
        which genuinely unmounts and takes the drive queue entry out
        (decision 18).  Twice on the window first, because the first click
        on an inactive window only brings it forward.
        """
        mac.click(*VOLUME_CLOSE[system])
        time.sleep(0.8)
        mac.click(*VOLUME_CLOSE[system])
        time.sleep(1.5)
        mac.drag(MOUNTED_DISK[system][0], MOUNTED_DISK[system][1],
                 TRASH[system][0], TRASH[system][1])
        if system != "6":
            # System 7 asks before it removes a non-ejectable disk from
            # the desktop, which is what a MacMount volume is: "it will
            # reappear when the Macintosh is restarted".  It will not, and
            # that sentence is written for internal hard disks — but the
            # confirmation is the Finder treating our volume as one of
            # those, which is exactly what the drive flags claim.
            mac.click(*TRASH_CONFIRM[system])
        mac.shot("trashed", settle=4.0)

    def after_trash():
        mac.click(*CP_TITLE[system])
        time.sleep(0.8)
        mac.click(*CP_TITLE[system])
        mac.shot("panel-after-trash", settle=3.0)

    return [("boot", boot), ("apple", apple_menu), ("panel", control_panel),
            ("choose", choose), ("drive", pick_drive), ("file", pick_file),
            ("mount", mount), ("desktop", desktop), ("open", open_volume),
            ("reopen", reopen), ("unmount", unmount),
            ("trash", trash), ("after", after_trash)]


# Where things are on the screen.
#
# Every one of these was read off a photograph rather than derived, and
# the two that could be derived say so.  The Control Panel window opens
# in the same place every time on a machine that boots the same way, which
# is what makes this work at all; when it stops working, the photograph
# from the step before shows why.
CONTROL_PANEL_Y = {"6": 106, "7": 115}

# Where an item's DITL rectangle lands on screen: add this to it.
#
# The two systems place the same items differently, and that is the whole
# reason one layout works on both.  System 6 draws them at their DITL
# coordinates inside the Control Panel's window, so the left 87 in
# mm_cdev.r is what keeps them clear of the icon list.  System 7 gives the
# panel a window of its own the size of the nrct rectangle and translates
# the items by that rectangle's top left, so the same 87 becomes the
# window's left edge and nothing is wasted.  Measured on both.
CP_ORIGIN = {"6": (96, 52), "7": (16, 56)}


def item_centre(system, top, left, bottom, right):
    ox, oy = CP_ORIGIN[system]
    return (ox + (left + right) // 2, oy + (top + bottom) // 2)


# The three buttons, from the rectangles in mm_cdev.r.
CHOOSE_BTN = {s: item_centre(s, 6, 89, 26, 203) for s in CP_ORIGIN}
MOUNT_BTN = {s: item_centre(s, 120, 89, 140, 169) for s in CP_ORIGIN}
UNMOUNT_BTN = {s: item_centre(s, 120, 177, 140, 267) for s in CP_ORIGIN}

# Standard File: the button that leaves the volume it opened on, and —
# System 7 only — the image's volume in the Desktop listing.
DRIVE_BTN = {"6": (357, 182), "7": (352, 150)}
DESKTOP_VOLUME = {"7": (150, 115), "6": (0, 0)}
# The second row of the file list.  The first is the volume's Desktop
# file, which Standard File shows because nothing on this volume marks
# it invisible — and which the panel refuses by name if you pick it,
# since detection is by content and a Desktop file is not an image.
IMAGE_ROW = {"6": (150, 145), "7": (150, 132)}
CLOSE_BOX = {"6": (104, 43), "7": (110, 44)}

# The volume MacMount mounts, as the third disk down the right-hand edge,
# and the close box of the window the Finder opens on it.
MOUNTED_DISK = {"6": (470, 172), "7": (470, 175)}
VOLUME_CLOSE = {"6": (37, 72), "7": (37, 72)}

# The MacMount icon inside System 7's Control Panels folder window.
CDEV_ICON = {"7": (365, 95), "6": (0, 0)}

# System 7's "are you sure you want to remove the disk" confirmation.
TRASH_CONFIRM = {"7": (400, 160), "6": (0, 0)}

# Somewhere in the Control Panel's title bar that is not its close box.
CP_TITLE = {"6": (300, 43), "7": (250, 44)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--image", default=os.path.join(REPO, "fixtures",
                                                    "hfs_800k.img"))
    ap.add_argument("--panel", default=os.path.join(REPO, "build", "m68k",
                                                    "MacMount.bin"))
    ap.add_argument("--system", default="6", choices=sorted(SYSTEMS))
    ap.add_argument("--mem", default=None, choices=["1M", "4M"],
                    help="default: the floor for the system chosen — 1 MB "
                         "for System 6, 4 MB for System 7, which will not "
                         "boot in less")
    ap.add_argument("--until", default=None,
                    help="stop after this step")
    ap.add_argument("--work", default=None)
    ap.add_argument("--no-prime", dest="prime", action="store_false",
                    help="skip giving the image a Desktop file first, which "
                         "is what a hand-made image looks like to a System 6 "
                         "Finder that cannot write to it")
    ap.add_argument("--keep-extras", action="store_true",
                    help="leave the stock System Folder alone, so MacMount "
                         "sits in the Control Panel list beside Apple's own")
    args = ap.parse_args()

    if not os.path.exists(args.panel):
        raise SystemExit("panel: no %s — build it with `make cdev`"
                         % args.panel)

    sysname, minmem = SYSTEMS[args.system]
    if args.mem is None:
        args.mem = minmem
    elif minmem == "4M" and args.mem != "4M":
        # Silently running a system at a size it cannot boot in produces a
        # blank screen and half an hour of looking at the driver.
        print("panel: System %s needs 4 MB; using 4M rather than %s"
              % (args.system, args.mem))
        args.mem = "4M"
    stock = os.path.join(VMAC_HOME, sysname)
    if not os.path.exists(stock):
        raise SystemExit("panel: no %s — run tools/vmac/setup.sh" % stock)

    work = args.work or os.path.join(REPO, "build", "vmac")
    os.makedirs(work, exist_ok=True)

    imgvol = os.path.join(work, "paneltest.hfv")
    boot = os.path.join(work, "panel-boot.hfv")

    # The image MacMount will be pointed at, as a file on a volume of its
    # own.  Copied first: priming writes to it, and a committed fixture is
    # not something a test may modify.
    image = os.path.join(work, "panel-image.img")
    shutil.copyfile(args.image, image)

    # Where a control panel lives.  System 6 keeps them loose in the
    # System Folder; System 7 moved them into a Control Panels folder, and
    # a cdev outside it is one the Apple menu will not offer.
    where = ("System Folder:MacMount" if args.system == "6"
             else "System Folder:Control Panels:MacMount")
    mkboot = [sys.executable, os.path.join(HERE, "mkboot.py"), stock, boot,
              "--finder", "--resource",
              "%s:%s" % (os.path.abspath(args.panel), where)]
    if args.system != "6" or args.keep_extras:
        mkboot.append("--keep-extras")
    run(*mkboot)

    for path in (emulator(args.mem), rom()):
        if not os.path.exists(path):
            raise SystemExit("panel: missing %s — run tools/vmac/setup.sh"
                             % path)

    if args.prime:
        prime_desktop_file(boot, image, args.mem, work, args.system)

    image_kb = os.path.getsize(image) // 1024
    make_image_volume(image, imgvol, max(2048, image_kb * 2))

    dpy = Display()
    proc = None
    try:
        proc = subprocess.Popen([emulator(args.mem), "-r", rom(), boot, imgvol],
                                env=dpy.env(),
                                stdout=subprocess.DEVNULL,
                                stderr=subprocess.DEVNULL,
                                start_new_session=True)
        mac = Mac(dpy, work, "sys%s%s" % (args.system,
                                          "-stock" if args.keep_extras else ""))
        for name, step in sequence(mac, args.system):
            if proc.poll() is not None:
                raise SystemExit("panel: emulator exited early (rc=%s)"
                                 % proc.returncode)
            step()
            if args.until == name:
                break
    finally:
        if proc and proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
        dpy.close()


if __name__ == "__main__":
    main()
