#!/usr/bin/env python3
"""volimg.py — volumes dropped on the panel and made into disk images, on
an emulated Plus, and every image compared with its disk byte for byte.

panel.py boots and opens the panel; then the commands below are handed to
its --live loop (tools/vmac/live.py): disks are inserted into the running
machine (tools/vmac/insert.py), their icons dragged onto the panel, the
question answered, the image saved on MMTest, and the rows it leaves
mounted.  Each disk is read on the host as soon as its copy is over, and
when the machine has gone the images are taken off MMTest with hfsutils
and held against what was read: 7.5.3 writes to every disk again later,
and a disk read at the end is not the one that was copied.

WHAT THE COMPARISON ALLOWS: nothing, for a disk the System could not
write (locked).  For one it could, either the one bit the panel sets in
the copy ("unmounted cleanly": byte 10 of an HFS volume's block 2, byte 6
of an HFS+ header, bit 0) and nothing else; or, where the panel left the
bit clear because block 2 was behind the File Manager's record, block
2's modification date and write count and nothing else (decision 58).  A Disk Copy 4.2 image has its header checked too: both
sizes, both checksums worked out again from what the file holds, the two
format bytes, the name.

WHAT MINI VMAC CANNOT SAY: its floppy driver is its own.  It has no tags
(the tag buffer call does nothing, so every tag is zero), no list of
formats, and a 1.4 MB disk is a hard disk to it.

    tools/vmac/volimg.py 6                  # System 6.0.8, every case
    tools/vmac/volimg.py 6 --multifinder
    tools/vmac/volimg.py 4                  # the floor: 4.1 at 512 KB
    tools/vmac/volimg.py 7.5 --cases locked,loose,hard,boot,same,mount
    tools/vmac/volimg.py 6 --hand           # boot, then WORK/live/cmd by hand

A panel built `make cdev MAC_DEFS=-DMM_VOLIMG_DIAG=1` leaves what each
copy measured in "MMVolImg Diag" on the startup disk, printed here.
"""
import argparse
import os
import random
import shutil
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import guard                                                # noqa: E402
import panel                                                # noqa: E402
from hfsvol import make_volume                              # noqa: E402
from make_fixtures import dc42_checksum                     # noqa: E402

FIX = os.path.join(REPO, "fixtures")

# The question (mac/mm_cdev.r, ALRT -4039 at 96,100 in global
# coordinates), the progress window's Cancel (DLOG -4045 at 80,80) and
# the panel's own box (-4047).
ASK_OK = (96 + (228 + 300) // 2, 100 + (132 + 152) // 2)
ASK_CANCEL = (96 + (148 + 216) // 2, 100 + (132 + 152) // 2)
BAR_CANCEL = (80 + (211 + 270) // 2, 80 + (51 + 71) // 2)

# The desktop's right-hand column, where the Finder puts each disk as it
# arrives: the startup disk, MMTest, then whatever is inserted.
# The fifth goes at the top of the next column, which the Control Panel's
# window covers until it is moved aside (WINDOW_SHIFT).
DISK_SLOT = [(470, 44 + 64 * i) for i in range(4)] + [(406, 44),
                                                        (406, 108)]
BOOT, TEST = DISK_SLOT[0], DISK_SLOT[1]
WINDOW_SHIFT = 80

# System 7.5.3 keeps its disks in one column, clear of the panel's window,
# which opens further left and is not moved; and a drop is let go in the
# middle of the list, the window being shorter than the older Systems'
# drop point.  Measured off a session driven by hand, 2026-12-24.
DISK_SLOT_75 = [(470, 48), (470, 105), (470, 153), (470, 208), (470, 263)]
TARGET_75 = (215, 190)
TITLE_75 = (215, 52)
SF_DESKTOP_75 = (350, 149)

# Standard File's put-file box at (60,80), per System: the Drive button
# (Desktop from System 7), and the volume to double-click in the list a
# System 7 Desktop shows.
SF_DRIVE = {"4": (313, 171), "6": (313, 171)}

# --cases writer, on 6.0.8's MultiFinder: MMTouch's icon in the startup
# disk's window (where MMLog's is, tools/vmac/panel.py LOG_APP_ICON), and
# a point of the Control Panel's window that the disk's window leaves
# showing, which brings the panel back in front.
WRITER_ICON = {"6": (108, 104)}
PANEL_BEHIND = {"6": (380, 290)}


def noise(size, seed):
    return random.Random(seed).randbytes(size)


def build_disk(path, kb, label, seed):
    """An HFS volume with a few files of noise on it, each contiguous."""
    files = []
    left = kb * 1024 * 6 // 10
    n = 0
    while left > 0:
        size = min(left, 180000 + 40000 * n)
        p = os.path.join(guard.PROC_TMP, "%s-%d.bin" % (label, n))
        with open(p, "wb") as f:
            f.write(noise(size, seed * 100 + n))
        files.append((p, "File %d" % n))
        left -= size
        n += 1
    make_volume(path, kb, label, files)
    for p, _ in files:
        os.unlink(p)


class Session:
    """panel.py --live, fed its commands a few at a time, so that what the
    host has to do between two of them (lock a disk's file) can be done."""

    def __init__(self, system, work, cmd, shift):
        self.system, self.work = system, work
        self.cmdf = os.path.join(work, "live", "cmd")
        self.logf = os.path.join(work, "live", "log")
        self.sent = 0
        self.disks = {}        # label -> path
        self.at = {}           # label -> where its icon is
        self.slots = DISK_SLOT_75 if system == "7.5" else DISK_SLOT
        self.boot, self.test = self.slots[0], self.slots[1]
        self.free = list(self.slots[2:])
        self.shift = shift     # how far left the panel's window was moved
        self.first_save = True
        self.changed = False   # every copy ends in the changed box
        open(self.cmdf, "w").close()
        env = dict(os.environ, HARNESS_KEEP_IMAGES="1")
        self.proc = subprocess.Popen(cmd, env=env)

    def do(self, *words):
        with open(self.cmdf, "a") as f:
            f.write(" ".join(str(w) for w in words) + "\n")
        self.sent += 1

    def wait(self, limit=1500):
        """Until every command sent has been answered in the log."""
        end = time.time() + limit
        while time.time() < end:
            if self.proc.poll() is not None:
                return False
            try:
                done = sum(1 for line in open(self.logf)
                           if line[9:].startswith("< "))
            except OSError:
                done = 0
            if done >= self.sent:
                return True
            time.sleep(0.5)
        raise SystemExit("volimg: the machine stopped answering (%d of %d "
                         "commands)" % (done, self.sent))

    def log_text(self):
        try:
            return open(self.logf).read()
        except OSError:
            return ""

    # --- the panel, wherever its window is now ---
    def panel_at(self, x, y):
        return (x - self.shift, y)

    def row(self, i):
        return self.panel_at(*panel.row_click(self.system, i))

    def mount_button(self):
        return self.panel_at(*panel.MOUNT_BTN[self.system])

    def target(self):
        if self.system == "7.5":
            return TARGET_75
        return self.panel_at(*panel.DROP_TARGET[self.system])

    # --- disks ---
    def disk(self, label, kb, seed):
        p = os.path.join(self.work + "-disks", label + ".dsk")
        build_disk(p, kb, label, seed)
        self.disks[label] = p
        return p

    def insert(self, label, tag=None):
        self.do("insert", self.disks[label])
        self.do("watch", tag or ("in-" + label), 8, 8)
        self.at[label] = self.free.pop(0)

    def eject(self, label):
        """To the Trash, which on these Finders ejects the disk."""
        x, y = self.at.pop(label)
        self.do("drag", x, y, *panel.TRASH[self.system])
        self.do("watch", "out-" + label, 5, 5)
        self.free.insert(0, (x, y))

    def drop(self, where, tag):
        # Selected, and then dragged after a pause: a press straight
        # after the click is a double click, and System 4.1's Finder
        # opens the disk.
        x, y = where
        self.do("click", x, y)
        self.do("watch", tag + "-selected", 2, 2)
        self.do("drag", x, y, *self.target())
        self.do("watch", tag + "-ask", 4, 4)

    def drive(self, n, tag):
        """Standard File's Drive button, n times, a photograph after
        each: two presses close together are one double click."""
        for i in range(n):
            self.do("click", *SF_DRIVE[self.system])
            self.do("shot", "%s-drive%d" % (tag, i + 1))

    def to_test(self, tag):
        """Standard File, the first time, taken to MMTest: it opens on
        the startup disk, and where it was left after that.  One press of
        Drive on the older Systems; on 7.5.3 the Desktop, the list, the
        volume by its first letters, and Return to open it."""
        if not self.first_save:
            return
        self.first_save = False
        if self.system == "7.5":
            self.do("click", *SF_DESKTOP_75)
            self.do("shot", tag + "-desktop")
            self.do("key", "Tab")
            self.do("type", "MM")
            self.do("key", "Return")
            self.do("shot", tag + "-mmtest")
        else:
            self.drive(1, tag)

    def save(self, tag, seconds=6, every=6):
        """OK to the question, the volume Standard File should save on,
        and Save."""
        self.do("click", *ASK_OK)
        self.do("shot", tag + "-saveas")
        self.to_test(tag)
        self.do("key", "Return")
        self.do("watch", tag + "-copy", seconds, every)
        if self.changed:
            self.do("click", *panel.ALERT_OK)
            self.do("shot", tag + "-changed-ok")


def compare(name, got, src, writable):
    """One image against its disk: `src` is the disk's bytes, or its
    path.  Returns the lines to print and whether it passed."""
    if isinstance(src, str):
        src = open(src, "rb").read()
    out, ok = [], True
    data = got
    if len(src) in (409600, 819200, 737280, 1474560) \
            and len(got) != len(src):
        # Disk Copy 4.2: the header, then the sectors, then the tags.  A
        # volume of a floppy's size that came off another drive (a CD's
        # partition) is a raw image, and exactly the volume's length.
        size = int.from_bytes(got[64:68], "big")
        tags = int.from_bytes(got[68:72], "big")
        want_tags = len(src) // 512 * 12 if len(src) in (409600,
                                                         819200) else 0
        data = got[84:84 + size]
        tag = got[84 + size:84 + size + tags]
        checks = [
            ("data size", size, len(src)),
            ("tag size", tags, want_tags),
            ("file size", len(got), 84 + len(src) + want_tags),
            ("data checksum", int.from_bytes(got[72:76], "big"),
             dc42_checksum(data)),
            ("tag checksum", int.from_bytes(got[76:80], "big"),
             dc42_checksum(tag[12:]) if tags else 0),
            ("encoding", got[80], {409600: 0, 819200: 1, 737280: 2,
                                   1474560: 3}[len(src)]),
            ("format", got[81], 0x02 if len(src) == 409600 else 0x22),
            ("private", int.from_bytes(got[82:84], "big"), 0x0100),
        ]
        for what, have, want in checks:
            if have != want:
                ok = False
                out.append("    header %s is %#x, want %#x"
                           % (what, have, want))
        out.append("    Disk Copy 4.2, named %r, %d tag bytes (%s)"
                   % (got[1:1 + got[0]].decode("mac_roman"), tags,
                      "all zero" if not any(tag) else "not all zero"))
    if len(data) != len(src):
        return out + ["    %d bytes against the disk's %d"
                      % (len(data), len(src))], False
    diff = [i for i in range(len(src)) if data[i] != src[i]]
    # The one bit: byte 10 of an HFS volume's block 2, and for an HFS+
    # volume byte 6 of its header, which is at the volume's block 2 or,
    # inside an HFS wrapper, at block 2 of the embedded volume.
    clean = [1034]
    if src[1024:1026] == b"H+":
        clean = [1024 + 6]
    elif src[1024:1026] == b"BD" and src[1024 + 124:1024 + 126] == b"H+":
        per = int.from_bytes(src[1024 + 20:1024 + 24], "big") // 512
        at = (int.from_bytes(src[1024 + 28:1024 + 30], "big")
              + int.from_bytes(src[1024 + 126:1024 + 128], "big") * per + 2)
        clean = [1034, at * 512 + 6]
    allowed = [i for i in clean
               if writable and i in diff and data[i] == src[i] | 0x01]
    rest = [i for i in diff if i not in allowed]
    # THE OTHER PASS (decision 58, ruled 2026-12-24).  Where block 2 was
    # behind the File Manager's own record the panel leaves the bit
    # clear, and the disk's block 2 moves on afterwards: an HFS volume's
    # image passes when the bit is clear in it and the only bytes that
    # differ are block 2's modification date (drLsMod) and write count
    # (drWrCnt).  Those two fields and no others, not "block 2".
    lsmod = range(1024 + 6, 1024 + 10)
    wrcnt = range(1024 + 70, 1024 + 74)
    left_clear = (writable and rest and src[1024:1026] == b"BD"
                  and src[1024 + 124:1024 + 126] != b"H+"
                  and not data[1034] & 0x01
                  and all(i in lsmod or i in wrcnt for i in rest))
    if left_clear:
        out.append("    identical except block 2's date and write count "
                   "(%d bytes); bit left clear" % len(rest))
        return out, ok
    out.append("    %d bytes differ from the disk%s"
               % (len(diff), ": the unmounted-cleanly bit" if diff
                  and not rest else ""))
    if rest:
        ok = False
        blocks = sorted({i // 512 for i in rest})
        out.append("    NOT ALLOWED: %d bytes in %d blocks, the first %s"
                   % (len(rest), len(blocks), blocks[:12]))
        if len(rest) <= 16:
            out.append("    at byte (image, disk): " + ", ".join(
                "%d (%02x, %02x)" % (i, data[i], src[i]) for i in rest))
    if not writable and diff:
        ok = False
    return out, ok


def fork_of(volume, name):
    """The data fork of a file at a volume's root, or None.  By hcopy
    alone: hfsvol.read_file lists the root first, and a System 7 volume's
    root has folders in it that its listing does not parse."""
    out = os.path.join(guard.PROC_TMP, "fork.bin")
    subprocess.run(["hmount", volume], capture_output=True, check=True)
    try:
        r = subprocess.run(["hcopy", "-r", ":" + name, out],
                           capture_output=True)
        if r.returncode != 0:
            return None
        with open(out, "rb") as f:
            return f.read()
    finally:
        subprocess.run(["humount", volume], capture_output=True)
        if os.path.exists(out):
            os.unlink(out)


def mounted_volumes(log):
    """The volumes on .MacMount's drives, from the last `drvq` in the log."""
    ours, vols = set(), []
    for line in log.splitlines():
        if "> drvq" in line:
            ours, vols = set(), []
        elif " drive " in line and ".MacMount" in line:
            ours.add(line.split(" ref ")[1].split()[0])
        elif " vol " in line and " dref " in line:
            name = line.split("vol ", 1)[1].split("vcbFlags")[0].strip()
            if line.split(" dref ")[1].split()[0] in ours:
                vols.append(name.strip("'"))
    return vols


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("system", choices=["4", "6", "7.5"])
    ap.add_argument("--multifinder", action="store_true")
    ap.add_argument("--mem", default=None)
    ap.add_argument("--speed", default="", choices=["", "1x"])
    ap.add_argument("--hand", action="store_true",
                    help="boot, open the panel, make the disks, and then "
                         "take WORK/live/cmd from whoever appends to it")
    ap.add_argument("--cases", default="locked,loose,hard,boot,same,"
                                       "noroom,mount",
                    help="comma-separated, run in the order given: "
                         "locked, loose, hard, boot, cancel (the startup "
                         "disk's copy stopped part way: with --speed 1x), "
                         "same, two (after loose and hard), noroom, mount, "
                         "ours (after mount), writer (alone, with "
                         "--writer and --multifinder)")
    ap.add_argument("--writer", default=None, metavar="APP",
                    help="put this application at the startup disk's "
                         "root in MMLog's place (build/mmtouch/"
                         "MMTouch.bin, tools/vmac/mmtouch): a program to "
                         "launch behind the panel, by hand")
    ap.add_argument("--expect-changed", action="store_true",
                    help="a panel built -DMM_VOLIMG_TOUCH=1 writes to "
                         "each volume half way through its copy: every "
                         "copy must end in the box that says the volume "
                         "changed, which is put away, and the images are "
                         "not compared")
    ap.add_argument("--cancel-big", type=int, default=0, metavar="MB",
                    help="`cancel` copies an empty volume of this size "
                         "instead of the startup disk: something that "
                         "lasts at the emulator's own speed, where a "
                         "System that will not be driven at 1x is run")
    ap.add_argument("--cancel-after", type=float, default=3.0,
                    help="seconds into the copy at which `cancel` presses "
                         "Cancel")
    ap.add_argument("--copy-seconds", type=int, default=8,
                    help="how long a copy is given before the next step")
    args = ap.parse_args()
    cases = [c for c in args.cases.split(",") if c]

    # One directory a kind of run, so that two runs of a batch do not
    # photograph over each other.
    tag = args.system + ("mf" if args.multifinder else "") + args.speed \
        + (args.mem or "") + ("hand" if args.hand else "")
    if args.cases != ap.get_default("cases"):
        tag += "-" + "+".join(cases)
    if args.expect_changed:
        tag += "-changed"
    work = os.path.join(guard.TMP, "volimg-" + tag)
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "live"))
    shutil.rmtree(work + "-disks", ignore_errors=True)
    os.makedirs(work + "-disks")

    boot_kb = os.path.getsize(os.path.join(
        panel.VMAC_HOME, panel.SYSTEMS[args.system][0])) // 1024
    # Room on MMTest for every image a run saves there, and some over.
    test_kb = boot_kb + 800 * 2 + 3072 + 2048 + 4096 \
        + args.cancel_big * 1024
    cmd = [sys.executable, os.path.join(HERE, "panel.py"), "--system",
           args.system, "--no-prime", "--live", "--until", "panel",
           "--volume-kb", str(test_kb), "--work", work]
    if args.mem:
        cmd += ["--mem", args.mem]
    if args.speed:
        cmd += ["--speed", args.speed]
    if args.multifinder:
        cmd += ["--multifinder"]
    if args.writer:
        cmd += ["--log-app", os.path.abspath(args.writer)]
    print("volimg:", " ".join(cmd[2:]))

    s = Session(args.system, work, cmd, WINDOW_SHIFT)
    s.changed = args.expect_changed
    s.disk("Locked", 800, 1)
    s.disk("Loose", 800, 2)
    s.disk("Hard", 3072, 3)
    s.disk("Small", 800, 4)
    boot_disk = os.path.join(work, "panel-boot.hfv")
    test_disk = os.path.join(work, "paneltest.hfv")
    images = []            # (name on MMTest, its disk, writable)
    writer_image = []      # the startup disk, copied with MMTouch running
    two = []               # the name the second of two disks was saved as
    absent = []            # (volume, name) that must not be there

    def copied(name, disk, writable):
        # THE DISK AS IT IS NOW, the copy just over, is what the image is
        # held against: 7.5.3 writes to every volume again when another
        # is mounted, and a disk read when the run has ended is then not
        # the disk the image was made of (VERIFIED.md).
        if s.wait():
            with open(disk, "rb") as f:
                images.append((name, disk, writable, f.read()))

    if args.hand:
        print("volimg: by hand: append to %s" % s.cmdf)
        return s.proc.wait()

    # The Control Panel's window out of the way of the second column of
    # disks, by its title bar.
    ox, oy = panel.CP_ORIGIN[args.system]
    if "writer" in cases or args.system == "7.5":
        s.shift = 0
    else:
        s.do("drag", ox + 160, oy - 10, ox + 160 - WINDOW_SHIFT, oy - 10)
        s.do("shot", "moved")

    for case in cases:
        if case == "locked":
            # A locked disk with no desktop file is one these Finders
            # will not put on the desktop at all ("Please unlock the
            # disk"), so it goes in unlocked once, comes out by the
            # Trash, is locked on the host and goes in again.
            if args.system != "7.5":
                s.insert("Locked", "prime-Locked")
                s.eject("Locked")
                s.wait()
            os.chmod(s.disks["Locked"], 0o444)
            s.insert("Locked")
            s.drop(s.at["Locked"], "locked")
            s.save("locked", args.copy_seconds)
            copied("Locked", s.disks["Locked"], False)
        elif case == "loose":
            s.insert("Loose")
            s.drop(s.at["Loose"], "loose")
            s.save("loose", args.copy_seconds)
            copied("Loose", s.disks["Loose"], True)
        elif case == "hard":
            s.insert("Hard")
            s.drop(s.at["Hard"], "hard")
            s.save("hard", args.copy_seconds)
            copied("Hard", s.disks["Hard"], True)
        elif case == "boot":
            s.drop(s.boot, "boot")
            s.save("boot", max(args.copy_seconds, 12), 6)
            copied(None, boot_disk, True)
        elif case == "cancel":
            if args.cancel_big:
                big = os.path.join(work + "-disks", "Big.dsk")
                make_volume(big, args.cancel_big * 1024, "Big", [])
                s.disks["Big"] = big
                s.insert("Big")
                s.drop(s.at["Big"], "cancel")
            else:
                s.drop(s.boot, "cancel")
            s.do("click", *ASK_OK)
            s.do("shot", "cancel-saveas")
            s.to_test("cancel")
            s.do("type", "Stopped")
            s.do("key", "Return")
            s.do("watch", "cancel-copy", args.cancel_after, 1)
            s.do("click", *BAR_CANCEL)
            s.do("watch", "cancel-after", 6, 3)
            absent.append((test_disk, "Stopped"))
        elif case == "same":
            s.drop(s.test, "same")
            s.do("click", *ASK_OK)
            s.do("shot", "same-saveas")
            s.to_test("same")
            s.do("type", "Itself")
            s.do("key", "Return")
            s.do("watch", "same-said", 3, 3)
            s.do("click", *panel.ALERT_OK)
            absent.append((test_disk, "Itself"))
        elif case == "noroom":
            # The hard disk's three megabytes onto an 800K floppy of its
            # own, put in for this: not one of the disks an image was
            # made of, which this would write to after the fact.  It is
            # the last drive, so Drive is pressed until it comes round,
            # past each disk in between; a locked one is announced in a
            # box of Standard File's own, which Return puts away.
            if "Hard" not in s.at:
                raise SystemExit("volimg: noroom needs hard")
            between = [d for d in ("Locked", "Loose", "Hard") if d in s.at]
            s.insert("Small")
            s.drop(s.at["Hard"], "noroom")
            s.do("click", *ASK_OK)
            s.do("shot", "noroom-saveas")
            if args.system == "7.5":
                # The Desktop, the list, the floppy by its first letters,
                # opened; the name is left as Standard File suggests it,
                # the volume's.  The next save starts from here.
                s.do("click", *SF_DESKTOP_75)
                s.do("key", "Tab")
                s.do("type", "Sm")
                s.do("key", "Return")
                s.do("shot", "noroom-small")
                name = "Hard"
            else:
                for d in between:
                    s.drive(1, "noroom-" + d)
                    if d == "Locked":
                        s.do("key", "Return")
                        s.do("shot", "noroom-locked")
                s.drive(1, "noroom-small")
                s.do("type", "No Room")
                name = "No Room"
            # 7.5.3's next save finds MMTest by name again; the older
            # Systems' would start from the floppy, so this case is their
            # last save.
            s.first_save = args.system == "7.5"
            s.do("key", "Return")
            s.do("watch", "noroom-said", 3, 3)
            s.do("click", *panel.ALERT_OK)
            absent.append((s.disks["Small"], name))
        elif case == "two":
            # Two disks in one drag, each asked about in its turn: Cancel
            # to the first question leaves that disk and goes on to the
            # second, whose image is saved under a name of its own.
            if "Hard" not in s.at or "Loose" not in s.at:
                raise SystemExit("volimg: two needs hard and loose")
            s.do("click", *s.at["Loose"])
            s.do("watch", "two-first", 2, 2)
            s.do("shiftclick", *s.at["Hard"])
            s.do("watch", "two-both", 3, 3)
            s.do("drag", *(s.at["Loose"] + s.target()))
            s.do("watch", "two-ask1", 4, 4)
            s.do("click", *ASK_CANCEL)
            s.do("watch", "two-ask2", 4, 4)
            s.do("click", *ASK_OK)
            s.do("shot", "two-saveas")
            s.to_test("two")
            s.do("type", "Second")
            s.do("key", "Return")
            s.do("watch", "two-copy", args.copy_seconds, args.copy_seconds)
            two.append("Second")
        elif case == "ours":
            # A volume MacMount itself mounted, dropped: refused by name
            # in a box, and nothing asked.  With a floppy and a hard disk
            # in (--cases loose,hard,mount,ours) the two mounts' icons
            # are the second column's, and the second is dragged; with a
            # third or fourth disk in, that place is a disk's.
            if "Locked" in s.at or "Small" in s.at:
                raise SystemExit("volimg: ours is aimed for loose, hard, "
                                 "mount and nothing else")
            s.do("click", 406, 108)
            s.do("watch", "ours-selected", 2, 2)
            s.do("drag", 406, 108, *s.target())
            s.do("watch", "ours-said", 4, 4)
            s.do("click", *panel.ALERT_OK)
            s.do("shot", "ours-after")
        elif case == "writer":
            # MMTouch launched from the startup disk's window, the panel
            # brought back in front of it, and the startup disk -- the
            # volume MMTouch writes to twice a second -- made into an
            # image.  The window is where the session found it (6.0.8's
            # MultiFinder): the panel is not moved for this case.
            s.do("click", BOOT[0], BOOT[1], 2)
            s.do("watch", "writer-window", 4, 4)
            s.do("click", *WRITER_ICON[args.system], 2)
            s.do("watch", "writer-launched", 20, 10)
            s.do("click", *PANEL_BEHIND[args.system])
            s.do("watch", "writer-behind", 10, 5)
            s.do("click", BOOT[0], BOOT[1])
            s.do("watch", "writer-selected", 2, 2)
            s.do("drag", BOOT[0], BOOT[1], *panel.DROP_TARGET[args.system])
            s.do("watch", "writer-ask", 6, 6)
            s.save("writer", args.copy_seconds,
                   max(10, args.copy_seconds // 6))
            s.do("watch", "writer-after", 10, 5)
            writer_image.append(boot_disk)
        elif case == "mount":
            if args.multifinder:
                # The Finder's layer is in front after a drag off the
                # desktop: the panel's title bar brings its own forward,
                # and presses nothing.
                s.do("click", ox + 160 - WINDOW_SHIFT, oy - 10)
                s.do("shot", "front")
            for i in range(len(images)):
                if args.system == "7.5":
                    # The desktop is in front after a drag: the title
                    # bar first, which presses nothing.  The startup
                    # disk's image is the last row and is mounted last,
                    # because its volume opens a window over the panel.
                    s.do("click", *TITLE_75)
                    s.do("watch", "mount-%d-front" % i, 2, 2)
                s.do("click", *s.row(i))
                s.do("watch", "mount-%d-row" % i, 2, 2)
                s.do("click", *s.mount_button())
                s.do("watch", "mount-%d" % i, 8, 8)
            s.do("drvq")
        else:
            raise SystemExit("volimg: no case %r" % case)
        if not s.wait():
            break
    if s.proc.poll() is not None:
        raise SystemExit("volimg: panel.py went (exit %d) before the "
                         "cases were over" % s.proc.returncode)
    s.do("drvq")
    s.do("shot", "end")
    s.wait()
    log = s.log_text()
    s.do("quit")
    rc = s.proc.wait()

    # --- on the host, the machine gone ---
    bad = 0
    images = [(n or panel_boot_name(d), d, w, snap)
              for n, d, w, snap in images]
    for name, disk, writable, snap in images:
        got = fork_of(test_disk, name)
        if got is None:
            print("volimg: %-10s NOT SAVED on MMTest" % name)
            bad += 1
            continue
        out, ok = compare(name, got, snap, writable)
        if args.expect_changed:
            # Not compared byte for byte: the volume was written to.  What
            # is read is the bit, and for a floppy's Disk Copy 4.2 file
            # its checksums against its own data (compare() puts a line
            # in `out` for each header field that is wrong).
            dc = len(got) != len(snap)
            data = got[84:84 + int.from_bytes(got[64:68], "big")] \
                if dc else got
            bit = "SET" if data[1034] & 1 else "clear"
            hdrbad = [l.strip() for l in out if "header" in l]
            print("volimg: %-10s saved; written to during its copy, so "
                  "not compared; the unmounted-cleanly bit is %s in the "
                  "image%s" % (name, bit, (
                      "; Disk Copy header wrong: " + "; ".join(hdrbad)
                      if hdrbad else "; Disk Copy checksums and sizes right"
                      if dc else "")))
            continue
        print("volimg: %-10s %s" % (name, "identical to its disk"
                                    if ok else "DIFFERS"))
        print("\n".join(out))
        bad += not ok
    if writer_image:
        # Which of MMTouch's writes fell inside the copy: the copy's
        # first tick and its length are in the diagnostic file, every
        # write's tick in MMTouch's log.
        log_ = fork_of(boot_disk, "MMTouch Log") or b""
        ticks = [int(x) for x in log_.decode("ascii", "replace").split("\r")
                 if x.strip().isdigit()]
        diag_ = (fork_of(test_disk, "MMVolImg Diag")
                 or fork_of(boot_disk, "MMVolImg Diag") or b"").decode(
            "mac_roman")
        t0 = n = None
        for word in diag_.replace("\r", " ").split():
            if word.startswith("t0"):
                t0 = int(word[2:])
            elif word.startswith("ticks"):
                n = int(word[5:])
        print("volimg: writer: %d writes logged, ticks %s to %s"
              % (len(ticks), ticks[:1], ticks[-1:]))
        if t0 is None or n is None:
            print("volimg: writer: no copy in the diagnostic file (a "
                  "panel built -DMM_VOLIMG_DIAG=1, and long enough?)")
            bad += 1
        else:
            inside = [t for t in ticks if t0 <= t <= t0 + n]
            before = [t for t in ticks if t < t0]
            after = [t for t in ticks if t > t0 + n]
            print("volimg: writer: the copy ran from tick %d for %d ticks "
                  "(%.0f s); writes before it %d, DURING IT %d, after it %d"
                  % (t0, n, n / 60.0, len(before), len(inside), len(after)))
    for name in two:
        # Whichever of the two came second: the image is one of them.
        got = fork_of(test_disk, name)
        if got is None:
            print("volimg: %-10s NOT SAVED" % name)
            bad += 1
            continue
        which = "Hard" if len(got) == os.path.getsize(s.disks["Hard"]) \
            else "Loose"
        out, ok = compare(name, got, s.disks[which], True)
        print("volimg: %-10s is %s's image, %s" % (
            name, which, "identical to its disk" if ok else "DIFFERS"))
        print("\n".join(out))
        bad += not ok
    for vol, name in absent:
        there = fork_of(vol, name) is not None
        print("volimg: %-10s %s on %s" % (name, "LEFT BEHIND" if there
              else "not left", os.path.basename(vol)))
        bad += there
    if "mount" in cases:
        up = mounted_volumes(log)
        want = [n for n, _, _, _ in images]
        print("volimg: mounted through .MacMount: %s" % up)
        if sorted(up) != sorted(want):
            print("volimg: WANTED %s" % want)
            bad += 1
    # Beside the images, and on the startup disk for a volume refused
    # before it had anywhere to be saved.
    for vol in (test_disk, boot_disk):
        diag = fork_of(vol, "MMVolImg Diag")
        for line in (diag or b"").decode("mac_roman").split("\r"):
            if line.strip():
                print("volimg: diag: " + line.strip())
    for d in (work, work + "-disks"):
        for f in os.listdir(d):
            if f.endswith(guard.BULKY):
                os.chmod(os.path.join(d, f), 0o644)
                os.unlink(os.path.join(d, f))
    shutil.rmtree(work + "-disks", ignore_errors=True)
    print("volimg: %s, panel.py exit %d; photographs and log in %s"
          % ("FAILED" if bad or rc else "ok", rc, work))
    return 1 if bad or rc else 0


def panel_boot_name(boot_disk):
    """What the startup disk is called, which is what its image is saved
    as: off the disk, since each System's is named differently."""
    with open(boot_disk, "rb") as f:
        f.seek(1024 + 36)
        b = f.read(28)
    return b[1:1 + b[0]].decode("mac_roman")


if __name__ == "__main__":
    sys.exit(main())
