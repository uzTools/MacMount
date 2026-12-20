#!/usr/bin/env python3
"""AFPProbe bench floppy: Apple's System Tools 6.0.8 (stripped as
bench-tools/plusfloppies.py does) + the AppleShare Chooser extension and the
.XPP/.AFPTranslator drivers (DRVR 40, 41) from Utilities 1 + AFPProbe.  Out: <out>.dsk (raw, for the emulator) and
<out>.image (Disk Copy 4.2, what the LC475 writes a floppy from).

    mkfloppy.py AFPProbe.bin OUTBASE WORKDIR [MacMount.bin [VOLNAME]]

With MacMount.bin the panel goes into the System Folder too (the bench
floppy for a mount over AppleShare, OPEN_ITEMS 2.37); the volume is then
named VOLNAME, default "MacMount AFP Plus".  STRIPRES names the resource
stripper (default: stripres.py on the PATH).
"""
import os, subprocess, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools"))
import make_fixtures as mf

probe, outbase, work = sys.argv[1:4]
panel = sys.argv[4] if len(sys.argv) > 4 else None
volname = sys.argv[5] if len(sys.argv) > 5 else "MacMount AFP Plus"
# MKFLOPPY_APP names the program on the disk (default AFPProbe); MKFLOPPY_SYSHEAP=128
# leaves the boot blocks' system heap at Apple's 128 KB (HeapTest's floppy).
appname = os.environ.get("MKFLOPPY_APP", "AFPProbe")
sysheap = os.environ.get("MKFLOPPY_SYSHEAP", "192")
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
    # The Installer's AppleShare package also adds DRVR 40 (.XPP) and 41
    # (.AFPTranslator) to the System file (Installer Script inra 5141, 5142) and the AppleShare
    # alert ALRT/DITL/STR# -15072;
    # without them the Chooser says "Some AppleShare resources were not
    # installed".  Utilities 1's System already holds both.
    hfs("hcopy", "-m", ":System Folder:System", os.path.join(work, "U1System.bin"))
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
    subprocess.run([sys.executable, os.environ.get("STRIPRES", "stripres.py"), sysbin,
                    "snd :2", "snd :3", "snd :4",
                    "+DRVR:40@" + os.path.join(work, "U1System.bin"),
                    "+DRVR:41@" + os.path.join(work, "U1System.bin"),
                    "+ALRT:-15072@" + os.path.join(work, "U1System.bin"),
                    "+DITL:-15072@" + os.path.join(work, "U1System.bin"),
                    "+STR#:-15072@" + os.path.join(work, "U1System.bin")], check=True, capture_output=True)
    hfs("hdel", ":System Folder:System")
    hfs("hcopy", "-m", sysbin, ":System Folder:System")
    hfs("hrename", ":", (volname if panel else "AFPProbe Plus") + ":")
    hfs("hcopy", "-m", os.path.join(work, "AppleShare.bin"), ":System Folder:AppleShare")
    hfs("hcopy", "-m", probe, ":" + appname)
    if panel:
        hfs("hcopy", "-m", panel, ":System Folder:MacMount")
    print(hfs("hvol").strip().splitlines()[-1]); print(hfs("hls", "-l", ":"), end="")
    print(hfs("hls", "-l", ":System Folder"), end="")
finally:
    subprocess.run(["humount", dsk], env=ENV, capture_output=True)
if panel and sysheap == "192":
    # bbSysHeapSize (boot blocks, offset 134): 128 KB leaves .MacMount no
    # room beside AppleShare's drivers on a 1 MB Plus ("error -108", BENCH
    # Session 10); 192 KB mounts.  The DC42 checksum below is of this data.
    d = bytearray(open(dsk, "rb").read())
    assert bytes(d[134:138]) == b"\x00\x02\x00\x00"
    d[134:138] = b"\x00\x03\x00\x00"
    open(dsk, "wb").write(d)
open(outbase + ".image", "wb").write(
    mf.build_dc42(volname if panel else "AFPProbe Plus", open(dsk, "rb").read(), tags=True, encoding=0x01, fmt=0x22))
