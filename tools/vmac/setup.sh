#!/bin/sh
# setup.sh — one-time build of the Mini vMac harness.
#
# Everything this fetches is either GPL source (Mini vMac) or Apple
# copyrighted material (the Macintosh Plus ROM, System 6.0.8) that must NOT
# be committed — the same rule fixtures/ follows for a different reason. So
# it fetches by URL and verifies by SHA-256 into vmac/, which .gitignore
# covers. Deliberately NOT under build/: `make clean` removes that whole
# tree, and re-downloading 80 MB because someone cleaned a build is not a
# reasonable thing to do to anybody.
#
# THE ONE FILE WITH NO URL:
#   System41.img    System 4.1, which panel.py --system 4 wants for the
#                   drag sender.  Nothing fetches it and nothing records
#                   where the one on this machine came from, so it is the
#                   only artefact here that a wipe of vmac/ could really
#                   have destroyed -- and one nearly did, by committing a
#                   symlink at that path.  So it is KEPT: this script
#                   copies it out to a cache of its own the first time it
#                   sees one, and copies it back when vmac/ has none.  A
#                   machine that has never had one is told, and only the
#                   System 4.1 tier is affected.
#   mv-1M-watch     the instrumented Mini vMac.  Not fetched and not
#                   cached: its source and its rebuild notes are a commit
#                   on the heap-exp branch.
#
#   $MM_VMAC_HOME   (default: vmac/ beside this repository's Makefile)
#     vMac.ROM          128 KB Macintosh Plus ROM (checksum 4D1F8172)
#     System6.hfv       System 6.0.8 hard-disk image
#     System7.hfv       System 7.0.1 hard-disk image (4 MB builds only)
#     System75.hfv      System 7.5.3 hard-disk image (4 MB builds only)
#     mv-4M/minivmac    4 MB Mac Plus, all out
#     mv-1M/minivmac    1 MB Mac Plus, all out — the primary target
#     mv-512K/minivmac  512 KB Mac Plus, all out — the FLOOR, and System
#                       4.1 is the only System here that boots on it
#     mv-4M-1x, mv-1M-1x  the same at authentic 7 MHz
#     cdromsetup.dsk    Apple's CD-ROM software 5.0.1, an 800K floppy image
#     extfs/            four files unpacked out of it, as MacBinary:
#                       Foreign File Access, High Sierra File Access and
#                       ISO 9660 File Access — Apple's external file
#                       system, which is what mounts an ISO 9660 volume —
#                       and Audio CD Access, its audio module, which
#                       nothing here installs unless it is asked for
#
# RAM size and speed are both COMPILE-time options in Mini vMac, which is
# why there are four builds rather than four flags. 1 MB is the floor target
# CLAUDE.md names, and only a 1x build may be quoted for timing.
#
# Usage:  tools/vmac/setup.sh        (idempotent; skips what is there)
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
VMAC_HOME=${MM_VMAC_HOME:-$REPO/vmac}
mkdir -p "$VMAC_HOME"
cd "$VMAC_HOME"

MV_URL=https://www.gryphel.com/d/minivmac/minivmac-36.04/minivmac-36.04.src.tgz
MV_SHA=9b7343cec87723177a203e69ad3baf20f49b4e8f03619e366c4bf2705167dfa4

# Mac Plus ROM v3 — the last one, and the one Mini vMac wants.
ROM_URL=https://archive.org/download/mac_rom_archive_-_as_of_8-19-2011/mac_rom_archive_-_as_of_8-19-2011.zip
ROM_MEMBER='4D1F8172 - MacPlus v3.ROM'
ROM_SHA=dd908e2b65772a6b1f0c859c24e9a0d3dcde17b1c6a24f4abd8955846d7895e7

SYS_URL=https://archive.org/download/system-6_202607/System6.hfv
SYS_SHA=6be139b315cb61f0b482f0ef1deb35ff35a5ae2a35e04d407f5bd1d4b333d749

# System 7.0.1, for the tier above the floor.  A Macintosh Plus runs it —
# the same 68000, the same ROM — so the ONLY thing that changes between
# this and System6.hfv is the operating system, which is the whole point:
# anything that behaves differently is the OS and not the machine.
#
# It will not boot in 1 MB, so probe.py forces 4 MB for it.  That is a
# fact about System 7, not a relaxation of the floor target, and the
# System 6 runs still happen at 1 MB.
SYS7_URL=https://archive.org/download/AppleMacintoshSystem701/System7_0_1.img
SYS7_SHA=068cdf59dd8254546f94231cbb591cd522826083a039b4545670458017925543

# System 7.5.3, the last System a Macintosh Plus will run, and the top of
# what this machine can say anything about.
#
# **Its Extensions folder is why this tier reads the way it does.** It
# carries Apple's CD-ROM stack — Apple CD-ROM, Foreign File Access, High
# Sierra File Access and ISO 9660 File Access, all dated 1995-96 — which
# is what makes `probe.py --stock-extfs` mount an ISO 9660 volume there
# with nothing of Apple's added by us, where 7.0.1 answers -58. A
# different 7.5.3 image might not carry them, and the run that would say
# so is that one. `VERIFIED.md` has both.
#
# These exact bytes are what every 7.5.3 result in this repository was
# measured on: an HFS volume named "System 7.5" built on 2017-05-04,
# 21411840 bytes, running Macintosh System 7.5.3. The item is somebody's
# in-browser Mini vMac demonstration, which is a fragile sort of home for
# it; the archive.org item hd1_20220715 holds a second copy of the
# identical file if this one goes.
SYS75_URL=https://archive.org/download/apple_macintosh_plus_7.5/hd1.img
SYS75_SHA=78b24e3d19aa6186b61eb2fdd7325f1b2ba2ed4f25dd7fc20a6eb41b6291eac4

check() { echo "$2  $1" | sha256sum -c - >/dev/null 2>&1; }

# The sibling project MacExtract fetches the same three artefacts and checks
# them against the same hashes, so if its cache is populated there is no
# reason to download them again.
#
# COPY, never link. A symlink would make this project's tests depend on
# another project's cache: clean it, or rebuild its emulator with different
# options, and MacMount breaks in a way that has nothing to do with
# MacMount. Worse, anything that wrote through the link would be writing
# into somebody else's working directory. 39 MB is a cheap price for not
# being entangled.
SIBLING=${XDG_CACHE_HOME:-$HOME/.cache}/macextract/vmac

borrow() {  # borrow <name> <sha256>
    [ -e "$1" ] && return 0
    [ -f "$SIBLING/$1" ] || return 1
    check "$SIBLING/$1" "$2" || return 1
    cp "$SIBLING/$1" "$1"
    echo "copied $1 from the macextract cache"
}

# System 4.1 has no URL, so what stands in for one is a copy kept OUTSIDE
# the repository, in this project's own cache rather than in the sibling's:
# writing into somebody else's cache is what the note above refuses to do
# with a symlink, and it is no better done with cp.
OWN=${XDG_CACHE_HOME:-$HOME/.cache}/macmount/vmac
SYS41_SHA=b163543a4236efd3524f79078ed92a7b604ef3e7f3ee6521407351eed5fdfc5b

keep() {    # keep <name> <sha256> -- cache what cannot be fetched
    if [ -e "$1" ]; then
        check "$1" "$2" || { echo "setup: $1 is not the disk this expects; left alone"; return 0; }
        [ -f "$OWN/$1" ] && return 0
        mkdir -p "$OWN" && cp "$1" "$OWN/$1" && echo "kept $1 in the macmount cache"
        return 0
    fi
    if [ -f "$OWN/$1" ] && check "$OWN/$1" "$2"; then
        cp "$OWN/$1" "$1"; echo "restored $1 from the macmount cache"; return 0
    fi
    echo "setup: no $1 here and none cached -- panel.py --system 4 cannot run"
}

fetch() {   # fetch <url> <dest> <sha256>
    if [ -e "$2" ] && check "$2" "$3"; then echo "have $2"; return 0; fi
    borrow "$2" "$3" && return 0
    echo "fetching $2"
    curl -fsSL -o "$2.part" "$1"
    check "$2.part" "$3" || {
        echo "setup: SHA-256 mismatch for $2 (got $(sha256sum <"$2.part" | cut -d' ' -f1))" >&2
        echo "setup: the upstream file changed; verify it by hand before trusting it" >&2
        exit 1; }
    mv "$2.part" "$2"
}

# Apple's ISO 9660 stack — Foreign File Access and the two File Access
# modules it loads.  OPEN_ITEMS 2.3 called finding a pinnable copy "a
# scavenging problem", because these never shipped as a standalone
# artefact: they came inside Apple's CD-ROM drive software.  This is one
# such distribution, an 800K floppy image, with a URL and a SHA-256 like
# everything else here.
#
# Version 5.0.1, dated December 1993.  What that means for the floor
# target is a question for the machine and not for this file; the runs
# are in VERIFIED.md.
CDSW_URL=https://archive.org/download/cd-rom-setup-for-macintosh/CD-ROM%20Setup.dsk
CDSW_SHA=5ecd806ed3d116fe53933c4e202ae289dbeab2d5b1b7cd2f9c4b4a0faba714fd

fetch "$MV_URL" minivmac.src.tgz "$MV_SHA"
fetch "$SYS_URL"  System6.hfv    "$SYS_SHA"
fetch "$SYS7_URL" System7.hfv    "$SYS7_SHA"
fetch "$SYS75_URL" System75.hfv  "$SYS75_SHA"

if [ -e vMac.ROM ] && check vMac.ROM "$ROM_SHA"; then
    echo "have vMac.ROM"
elif borrow vMac.ROM "$ROM_SHA"; then
    :
else
    echo "fetching vMac.ROM (from a 55 MB collection — one member is used)"
    curl -fsSL -o macroms.zip "$ROM_URL"
    python3 - "$ROM_MEMBER" <<'PY'
import zipfile, sys
open("vMac.ROM", "wb").write(zipfile.ZipFile("macroms.zip").read(sys.argv[1]))
PY
    check vMac.ROM "$ROM_SHA" || { echo "setup: ROM SHA-256 mismatch" >&2; exit 1; }
    rm -f macroms.zip
fi

fetch "$CDSW_URL" cdromsetup.dsk "$CDSW_SHA"

# The files out of it, as MacBinary so the resource forks survive — an
# INIT with no resource fork is an empty file.  Extracted once, here,
# rather than every time a probe runs: hfsutils works through a per-user
# current volume, and two runs mounting disks at the same time would
# fight over it.
#
# THE FOURTH IS APPLE'S AUDIO PRESENTATION and nothing here installs it
# by default.  `Audio CD Access` is a module of Foreign File Access
# rather than a hook of its own, and it is what puts `Audio CD 1` and
# its track files on the desktop in front of a drive with music in it.
# This is the only copy of it on the shelf, and what asks for it is CD
# File Access's harness, which compares the two presentations.
if [ -e extfs/stamp ] && [ "$(cat extfs/stamp)" = "$CDSW_SHA" ]; then
    echo "have extfs/"
else
    command -v hmount >/dev/null || {
        echo "setup: hfsutils is needed to unpack cdromsetup.dsk" >&2; exit 1; }
    rm -rf extfs; mkdir extfs
    hmount cdromsetup.dsk >/dev/null
    hcd ':CD-ROM Software'
    for f in "Foreign File Access" "High Sierra File Access" \
             "ISO 9660 File Access" "Audio CD Access"; do
        hcopy -m "$f" "extfs/$f.bin"
    done
    humount cdromsetup.dsk >/dev/null 2>&1 || true
    for f in "Foreign File Access" "High Sierra File Access" \
             "ISO 9660 File Access" "Audio CD Access"; do
        [ -s "extfs/$f.bin" ] || {
            echo "setup: $f did not come out of cdromsetup.dsk" >&2; exit 1; }
    done
    echo "$CDSW_SHA" > extfs/stamp
    echo "unpacked extfs/ from cdromsetup.dsk"
fi

build_mv() {    # build_mv <dir> <memsize> <speed>
    [ -e "$1/minivmac" ] && { echo "have $1/minivmac"; return 0; }
    if [ -x "$SIBLING/$1/minivmac" ]; then
        cp -a "$SIBLING/$1" "$1"
        echo "copied $1 from the macextract cache"
        return 0
    fi
    rm -rf "$1"
    mkdir -p "$1"
    tar xzf minivmac.src.tgz -C "$1" --strip-components=1
    ( cd "$1"
      gcc -o setup_t setup/tool.c
      ./setup_t -t lx64 -m Plus -mem "$2" -speed "$3" -as 0 -bg 1 \
                -sound 0 -magnify 0 -drives 6 -n "macmount-$2" > setup.sh
      bash setup.sh >/dev/null
      make >/dev/null 2>&1 )
    [ -x "$1/minivmac" ] || { echo "setup: failed to build $1/minivmac" >&2; exit 1; }
    echo "built $1/minivmac"
}

# 'a' is all out: correctness does not depend on speed, and a probe that
# takes a minute of Mac Plus time takes a second of this.
build_mv mv-4M 4M a
build_mv mv-1M 1M a
# The FLOOR: 512 KB, which is what a Macintosh 512Ke has.  Mini vMac has
# no 512Ke model, so this is a Plus with half the RAM — the same 68000 and
# the same 128K ROM, which is what a 512Ke is but for the SCSI port it has
# not got, and nothing here reaches SCSI except through the host disk's
# own driver.  Only System 4.1 runs on it: System 6 wants a megabyte.
build_mv mv-512K 512K a
# 'z' is authentic 7 MHz, and the only build a timing claim may come from.
build_mv mv-4M-1x 4M z
build_mv mv-1M-1x 1M z

keep System41.img "$SYS41_SHA"

echo "setup: ready in $VMAC_HOME"
