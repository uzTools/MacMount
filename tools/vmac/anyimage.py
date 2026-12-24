#!/usr/bin/env python3
"""anyimage.py — images whose file system no Macintosh reads by itself,
loaded and mounted on an emulated Plus (decision 55).

A PC's floppy, an Apple II's, a UDF disc, a Mac OS Extended volume and a
Disk Copy file with nothing known inside: every one has to load.  Where
an extension reads it (PC Exchange, on the 7.5.3 disk) it has to be in the
volume list; everywhere else Mount has to say what is missing, leave no
drive behind, and leave the machine running.

panel.py boots and loads; the clicks are its --live loop's.

    tools/vmac/anyimage.py 7.5 read     # PC Exchange's, and opens a file
    tools/vmac/anyimage.py 7.5 other    # what it does not read
    tools/vmac/anyimage.py 7 read       # without PC Exchange
    tools/vmac/anyimage.py 6 other

Two sets of three, because panel.py cannot say where more than that are in
System 7's file list.
"""
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.dirname(HERE))
import guard                                                # noqa: E402
import panel                                                # noqa: E402

FIX = os.path.join(REPO, "fixtures")
SETS = {
    "other": [("dc42_noise.image", None), ("udf_disc.img", None),
              ("hfsplus_bare.img", None)],
    "read": [("pc_720k.img", "PCDISK720"), ("dc42_prodos.image", "PRODISK"),
             ("pc_hd.img", "PCHARD")],
    # With no CD-ROM software on the disk: 6.0.8's and 7.0.1's.
    "cd": [("iso_basic.iso", None), ("hs_basic.iso", None)],
}
# The third icon down the right of the 7.5.3 desktop.
FIRST_VOLUME = (476, 150)


def main():
    system = sys.argv[1]
    which = SETS[sys.argv[2]]
    exchange = system == "7.5" and sys.argv[2] == "read"
    work = os.path.join(guard.TMP, "anyimage-%s-%s" % (system, sys.argv[2]))
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(os.path.join(work, "live"))
    names = [n for n, _ in which]
    lines = []

    def do(*w):
        lines.append(" ".join(str(x) for x in w))

    def mount(row, tag, box):
        do("click", *panel.row_click(system, row))
        do("click", *panel.MOUNT_BTN[system])
        do("watch", tag, 6, 3)
        do("drvq")
        if box:
            do("click", *panel.ALERT_OK)
            do("shot", tag + "-after")

    for i, n in enumerate(names):
        mount(i, n.split(".")[0], not exchange)
    if exchange:
        do("click", *FIRST_VOLUME, 2)
        do("watch", "volume", 4, 2)
        do("type", "r")
        do("cmd", "o")
        do("watch", "file", 20, 5)
    do("quit")
    with open(os.path.join(work, "live", "cmd"), "w") as f:
        f.write("\n".join(lines) + "\n")
    cmd = [sys.executable, os.path.join(HERE, "panel.py"), "--system",
           system, "--no-prime", "--live", "--work", work, "--gallery"]
    for i, n in enumerate(names):
        cmd += ["--image" + ("" if i == 0 else str(min(i + 1, 3))),
                os.path.join(FIX, n)]
    rc = subprocess.run(cmd).returncode

    # The last reading of the queue: what is mounted, and our drives.
    text = open(os.path.join(work, "live", "log")).read()
    last = text[text.rindex("> drvq"):]
    vols = re.findall(r"vol '([^']*)'", last)
    ours = last.count(".MacMount")
    want = [v for _, v in which] if exchange else []
    ok = rc == 0 and ours == len(want) and all(v in vols for v in want) \
        and text.rstrip().endswith("quit")
    print("anyimage: %s %s: volumes %s, %d of our drives: %s"
          % (system, sys.argv[2], vols, ours, "ok" if ok else "FAILED"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
