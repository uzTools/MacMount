"""swapfloppy.py — Basilisk II booting System 6.0.8 from a FLOPPY.

WHY THIS EXISTS.  Mini vMac gives every disk image a drive of its own
and cannot model one drive with disks going in and out of it, so no
question about floppy SWAPPING can be asked of it — which is what
`VERIFIED.md` had to withdraw three runs over.  Basilisk II has a single
`--floppy`, and it does boot from it.

HOW FAR IT GOT, so the next session starts here rather than at the
beginning:

  * `modelid 14` (Quadra 900) is refused by the floppy's own System:
    "System 6.0.8 does not work on this model".  `modelid 5`, a Mac IIci,
    is accepted.
  * It then stops on "This Macintosh is set for 32-bit addressing ...
    System 6.0.8 does not work with 32-bit addressing", offering 24-Bit
    and Restart.  So the floppy's System really is running: those are its
    dialogs, not Basilisk's.
  * CLICKING THAT BUTTON HAS NOT WORKED.  The Mac cursor stays where it
    started however the host pointer is moved, with the display sized to
    the emulated screen (quadra.py's rule, so root coordinates are Mac
    coordinates), with separate mousedown/mouseup, with motion events
    before the click, and with xdotool windowactivate/windowfocus.  The
    technique is quadra.py's and works there.  Unresolved.

WHAT TO TRY NEXT, in the order they are likely to pay:
  * Avoid the dialog rather than click it — a PRAM file set to 24-bit
    addressing, or a boot floppy built for the model.
  * Find what quadra.py's working runs do that this does not; the two
    look identical and one of them delivers input.
"""

import os, subprocess, sys, time
HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tools", "vmac"))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, "tools"))
import guard
from run import Display, child_pid, sparse_copy
from quadra import BII_HOME, write_prefs

MODELID = sys.argv[1] if len(sys.argv) > 1 else "5"
args_x = int(sys.argv[2]) if len(sys.argv) > 2 else 431
args_y = int(sys.argv[3]) if len(sys.argv) > 3 else 188
# A run directory under .tmp/, never /tmp (tools/guard.py).
work = guard.run_dir("biiswap")
# The floppy swapcount.py builds.  It deletes its disks when it ends, so
# keep one for this with `HARNESS_KEEP_IMAGES=1 tools/vmac/swapcount.py
# --work build/swap`, or point MM_SWAP_FLOPPY at one.
A_SRC = os.environ.get("MM_SWAP_FLOPPY", os.path.join(
    REPO, "build", "swap", "A-SystemTools.dsk"))
if not os.path.exists(A_SRC):
    raise SystemExit("swapfloppy: no %s" % A_SRC)
A = sparse_copy(A_SRC, os.path.join(work, "floppy.img"))
# The pinned Mac OS 8.1 volume used to be booted writable IN PLACE.
# Basilisk II cannot open a qcow2 overlay, so it gets a sparse copy in the
# run directory — the one per-run copy tools/guard.py allows — deleted
# when the run ends.
SYS = sparse_copy(os.path.join(BII_HOME, "MacOS81.dsk"),
                  os.path.join(work, "MacOS81.dsk"))

prefs = os.path.join(work, "prefs")
write_prefs(prefs, os.path.join(BII_HOME, "Quadra650.ROM"), [SYS], 64)
import re
_txt = open(prefs).read()
open(prefs, "w").write(re.sub(r"modelid \d+", "modelid %s" % MODELID, _txt))
with open(prefs, "a") as f:
    f.write("floppy %s\n" % A)          # ONE floppy drive

dpy = None
p = None
LIMIT = 300                 # 140 s of waits, a boot, and a margin
try:
    dpy = Display("640x480x24", limit=LIMIT + 30)
    with open(os.path.join(work, "bii.log"), "w") as log:
        p = guard.spawn(["BasiliskII", "--config", prefs], limit=LIMIT,
                        env=dpy.env(), stdout=log, stderr=subprocess.STDOUT)
    emu = child_pid(p)      # Basilisk's own descriptors, not timeout's
    def shot(n, wait):
        time.sleep(wait)
        dpy.screenshot_root(os.path.join(work, "bii-%d.png" % n))
        return n

    def focus():
        # No window manager, so Basilisk II's window never receives focus
        # on its own and never starts tracking the host pointer.  The Mac
        # cursor sits where it started and every click lands nowhere.
        w = subprocess.run(["xdotool", "search", "--name", "Basilisk"],
                           env=dpy.env(), capture_output=True,
                           text=True).stdout.split()
        if not w:
            w = subprocess.run(["xdotool", "search", "--onlyvisible",
                                "--name", "."], env=dpy.env(),
                               capture_output=True, text=True).stdout.split()
        for wid in w[:1]:
            for a in (["windowactivate", wid], ["windowfocus", wid]):
                subprocess.run(["xdotool"] + a, env=dpy.env(),
                               capture_output=True)
        return w[:1]

    def click(x, y):
        # The display is sized to the emulated screen, so root coordinates
        # ARE Macintosh screen coordinates -- quadra.py's rule.  And the
        # press and release are separate, with a pause: a single xdotool
        # "click" is too fast for Basilisk's event loop to see.
        # A few moves first: Basilisk places the Mac cursor from pointer
        # MOTION, so one jump with no motion before it moves nothing.
        for step in (40, 20, 0):
            subprocess.run(["xdotool", "mousemove", str(x + step),
                            str(y + step)], env=dpy.env(),
                           capture_output=True)
            time.sleep(0.2)
        for a in (["mousemove", str(x), str(y)], ["mousedown", "1"],
                  ["mouseup", "1"]):
            subprocess.run(["xdotool"] + a, env=dpy.env(), capture_output=True)
            time.sleep(0.3)

    shot(1, 70)
    print("focused:", focus())
    click(args_x, args_y)    # the 24-Bit button: System 6.0.8 needs it
    for n, wait in ((2, 45), (3, 25)):
        shot(n, wait)
        print("shot %d, floppy fd open: %s" % (n, any(
            os.path.realpath("/proc/%d/fd/%s" % (emu, f)) == os.path.realpath(A)
            for f in os.listdir("/proc/%d/fd" % emu))))
finally:
    guard.reap(p)
    if dpy:
        dpy.close()
    guard.finish(work)
