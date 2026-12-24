#!/usr/bin/env python3
"""openapp.py — MMOpen under a Finder: double-click an image, look.

    tools/vmac/openapp.py [--system 6] [--multifinder] [--mem 1M] STEP...

A volume "MMTest" holds the images, typed BINA/MMnt, and MMOpen.  Every
step photographs the screen into the run's directory.  Steps:

    open N      double-click the Nth file of the window (0 first)
    vol         open the MMTest window
    cp          open the Control Panel from the Apple menu
    cpclose     close it
    fcbs        print the open files, out of the emulated RAM
    click X,Y   dbl X,Y   drag X,Y,X,Y   key NAME   wait S   shot NAME
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import guard                                                # noqa: E402
import panel                                                # noqa: E402
from run import Display, sparse_copy                        # noqa: E402
from hfsvol import make_volume, add_file, run as hrun       # noqa: E402

REPO = panel.REPO
NAMES = ["A Test.img", "B Test.img", "C Test.img", "D Test.img",
         "E Test.img", "F Test.img", "G Test.img", "H Test.img",
         "I Test.img"]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--system", default="6", choices=["4", "6", "7", "7.5"])
    ap.add_argument("--multifinder", action="store_true")
    ap.add_argument("--mem", default=None)
    ap.add_argument("--image", action="append", default=None)
    ap.add_argument("--adc", action="store_true",
                    help="after priming, make each image an ADC NDIF "
                         "(a compressed image whose volume has a Desktop "
                         "file, so the Finder does not unmount it)")
    ap.add_argument("--no-prime", dest="prime", action="store_false")
    ap.add_argument("--creator", default="MMnt")
    ap.add_argument("--type", default="BINA")
    ap.add_argument("--helper-name", default="MMOpen")
    ap.add_argument("--also", action="append", default=[],
                    metavar="FILE:NAME", help="a MacBinary file more on the "
                    "image volume, such as the creator's own program")
    ap.add_argument("--panel", default=panel.DEFAULT_PANEL)
    ap.add_argument("--no-panel", action="store_true")
    ap.add_argument("--helper", default=os.path.join(REPO, "build-mac", "openers",
                                                     "MMOpen.bin"))
    ap.add_argument("--cols", type=int, default=6)
    ap.add_argument("--dy", type=int, default=70)
    ap.add_argument("--work", default=None)
    ap.add_argument("steps", nargs="*")
    a = ap.parse_args()

    s = a.system
    images = a.image or [os.path.join(REPO, "fixtures", "hfs_800k.img")]
    mem = a.mem or ("4M" if a.multifinder or s[0] == "7" else "1M")
    work = guard.work_dir(a.work, "openapp")
    boot = os.path.join(work, "boot.hfv")
    vol = os.path.join(work, "images.hfv")

    stock = {"4": "System41.img", "6": "System6.hfv", "7": "System7.hfv",
             "7.5": "System75.hfv"}[s]
    cmd = [sys.executable, os.path.join(HERE, "mkboot.py"),
           os.path.join(panel.VMAC_HOME, stock), boot, "--finder"]
    if s[0] not in "46":
        cmd.append("--keep-extras")     # the Control Panels folder
    if a.multifinder:
        mf, dah, _ = panel.MF_FILES["6"]
        cmd += ["--keep", mf, "--keep", dah, "--startup", "MultiFinder"]
    if not a.no_panel:
        where = "System Folder:MacMount" if s[0] in "46" \
            else "System Folder:Control Panels:MacMount"
        cmd += ["--resource", "%s:%s" % (os.path.abspath(a.panel), where)]
    panel.run(*cmd)

    copies = []
    for n, src in enumerate(images):
        dst = os.path.join(work, "image-%d.img" % n)
        sparse_copy(src, dst)
        if a.prime:
            panel.prime_desktop_file(boot, dst, mem, work, s, "prime%d" % n)
        copies.append(dst)
    names = NAMES[:len(copies)]
    files = [(c, n) for c, n in zip(copies, names)]
    if a.adc:
        import make_fixtures
        files = []
        for c, n in zip(copies, names):
            with open(c, "rb") as f:
                raw = f.read()
            with open(c + ".adc", "wb") as f:
                f.write(make_fixtures.build_ndif_adc(
                    "Disk Copy 6 Image",
                    make_fixtures.dense_patch(raw, at=len(raw) // 2)))
            files.append((c + ".adc", n, True))
    make_volume(vol, 16384, "MMTest", files)
    hrun("hmount", vol)
    try:
        for n in names:
            hrun("hattrib", "-t", a.type, "-c", a.creator, ":" + n)
    finally:
        subprocess.run(["humount", vol], capture_output=True)
    add_file(vol, a.helper, a.helper_name, macbinary=True)
    for spec in a.also:
        path, name = spec.rsplit(":", 1)
        add_file(vol, path, name, macbinary=True)

    dpy = proc = None
    try:
        dpy = Display(limit=930)
        proc = guard.spawn([panel.emulator(mem), "-r", panel.rom(), boot, vol],
                           limit=900, env=dpy.env(),
                           stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL)
        mac = panel.Mac(dpy, work, "open")
        time.sleep(30)
        mac.shot("desktop", settle=0)
        x0, y0 = panel.IMAGE_FILE_ICON[s]
        x1 = panel.SECOND_FILE_ICON[s][0]
        it = iter(a.steps)
        for st in it:
            if st == "vol":
                mac.click(*panel.IMAGE_DISK[s], count=2)
                mac.shot("window", settle=5)
            elif st == "open":
                n = int(next(it))
                mac.click(x0 + (x1 - x0) * (n % a.cols),
                          y0 + a.dy * (n // a.cols), count=2)
                mac.shot("open%d-2s" % n, settle=2)
                mac.shot("open%d-10s" % n, settle=8)
            elif st == "cp":
                mac.press(14, 10)
                mac.move(20, 40)
                time.sleep(1)
                mac.release(60, panel.CONTROL_PANEL_Y[s])
                if s[0] == "7":
                    mac.shot("cp-folder", settle=4)
                    mac.click(*panel.CDEV_ICON[s], count=2)
                mac.shot("cp", settle=8)
            elif st == "cpclose":
                mac.click(*panel.CLOSE_BOX[s])
                mac.shot("cpclose", settle=4)
            elif st in ("click", "dbl"):
                x, y = next(it).split(",")
                mac.click(int(x), int(y), count=2 if st == "dbl" else 1)
                mac.shot(st, settle=4)
            elif st == "drag":
                x, y, u, v = [int(t) for t in next(it).split(",")]
                mac.drag(x, y, u, v)
                mac.shot("drag", settle=3)
            elif st == "key":
                mac.key(next(it))
                mac.shot("key", settle=3)
            elif st == "fcbs":
                from leaks import fcb_dump
                from soak import MacRAM, MEM_BYTES
                ram = MacRAM(panel.child_pid(proc), MEM_BYTES[mem])
                if not ram.find():
                    raise SystemExit("openapp: the Mac's RAM was not found")
                total = (ram.u16(ram.ptr(0x034E)) - 2) // ram.u16(0x03F6)
                d = fcb_dump(ram)
                print("openapp: volumes %d, open files %d of %d: %s"
                      % (len(ram.volumes()), len(d), total,
                         ", ".join(n or "-" for _, (n, _r)
                                   in sorted(d.items()))))
                ram.close()
            elif st == "wait":
                time.sleep(float(next(it)))
            elif st == "shot":
                mac.shot(next(it), settle=0)
            else:
                raise SystemExit("openapp: no step %r" % st)
    finally:
        guard.reap(proc)
        if dpy:
            dpy.close()
    print("openapp: %s" % work)


if __name__ == "__main__":
    main()
