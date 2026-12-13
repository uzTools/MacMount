#!/usr/bin/env python3
"""AFPProbe bench floppy: Apple's System Tools 6.0.8 (stripped as
bench-tools/plusfloppies.py does) + the AppleShare Chooser extension from
Utilities 1 + AFPProbe.  Out: <out>.dsk (raw, for the emulator) and
<out>.image (Disk Copy 4.2, what the LC475 writes a floppy from).

    mkfloppy.py AFPProbe.bin OUTBASE WORKDIR
"""
import os, subprocess, sys
sys.path.insert(0, "/home/claude/macmount/tools")
import make_fixtures as mf

probe, outbase, work = sys.argv[1:4]
os.makedirs(work, exist_ok=True)
DIR = "/media/mac/OS/System 6/System 6/System 6.0.8/"
ENV = dict(os.environ, HOME=work)           # hfsutils' ~/.hcwd, private


def hfs(*a):
    r = subprocess.run(a, env=ENV, capture_output=True, text=True)
    if r.returncode:
        raise SystemExit("%s: %s" % (" ".join(a), r.stderr.strip()))
    return r.stdout


def raw(name):
    d = open(DIR + name, "rb").read()
    assert d[82:84] == b"\x01\x00"
    return d[84:84 + 819200]


u1 = os.path.join(work, "u1.dsk"); open(u1, "wb").write(raw("Utilities 1.image"))
hfs("hmount", u1)
try:
    hfs("hcopy", "-m", ":System Folder:AppleShare", os.path.join(work, "AppleShare.bin"))
finally:
    hfs("humount", u1)
dsk = outbase + ".dsk"
open(dsk, "wb").write(raw("System Tools.image"))
hfs("hmount", dsk)
try:
    for gone in (":Installer", ":Installer Script", ":Read Me",
                 ":System Folder:Monitors", ":System Folder:Startup Device",
                 ":System Folder:Clipboard File", ":System Folder:General"):
        hfs("hdel", gone)
    sysbin = os.path.join(work, "System.bin")
    hfs("hcopy", "-m", ":System Folder:System", sysbin)
    subprocess.run([sys.executable, "/home/claude/bench-tools/stripres.py", sysbin,
                    "snd :2", "snd :3", "snd :4"], check=True, capture_output=True)
    hfs("hdel", ":System Folder:System")
    hfs("hcopy", "-m", sysbin, ":System Folder:System")
    hfs("hrename", ":", "AFPProbe Plus:")
    hfs("hcopy", "-m", os.path.join(work, "AppleShare.bin"), ":System Folder:AppleShare")
    hfs("hcopy", "-m", probe, ":AFPProbe")
    print(hfs("hvol").strip().splitlines()[-1]); print(hfs("hls", "-l", ":"), end="")
    print(hfs("hls", "-l", ":System Folder"), end="")
finally:
    subprocess.run(["humount", dsk], env=ENV, capture_output=True)
open(outbase + ".image", "wb").write(
    mf.build_dc42("AFPProbe Plus", open(dsk, "rb").read(), tags=True, encoding=0x01, fmt=0x22))
