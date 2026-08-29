#!/bin/sh
# setup.sh — one-time build of the Basilisk II harness, for Mac OS 8.1.
#
# The tier above everything tools/vmac/ can reach.  Mini vMac is a
# Macintosh Plus and stops at System 7.5.5, so Mac OS 8 needs a different
# machine as well as a different System: a Quadra 650, which is a 68040.
#
# What that changes, and what it does not:
#
#   - It is still a 68000-family Macintosh, so the SAME `.MacMount` DRVR
#     runs.  No code is selected by machine any more than by system
#     version, which is the claim this tier is here to test.
#   - The CPU has an MMU and an FPU and does not fault on a misaligned
#     word.  So this tier CANNOT stand in for the Plus on alignment: it is
#     a test of the operating system, not of the instruction set.  The
#     floor target is still System 6.0.8 on a Plus at 1 MB and every
#     claim about it still comes from tools/vmac/.
#
# Same rules as tools/vmac/setup.sh, for the same reasons: everything is
# fetched by URL and verified by SHA-256 into a gitignored directory, and
# none of it may be committed.  The ROM is Apple's; so is Mac OS 8.1.
#
#   $MM_BII_HOME    (default: bii/ beside this repository's Makefile)
#     Quadra650.ROM     1 MB Quadra 610/650/800 ROM (checksum F1ACAD13),
#                       which is the ROM Basilisk II wants for a 68040
#     MacOS81.dsk       a 2 GB HFS volume with Mac OS 8.1 already on it
#
# The ROM comes out of the SAME collection tools/vmac/setup.sh takes the
# Macintosh Plus ROM from — one 55 MB zip, two members — so a machine that
# has run that script has already paid for the download once.  It is not
# shared between the two directories all the same: vmac/ holds a Plus ROM
# and bii/ holds a Quadra one, and a harness that reached into another
# harness's directory would break when either was cleaned.
#
# Basilisk II itself is NOT built here.  It is a Debian package
# (basilisk2), unlike Mini vMac, whose RAM size and speed are compile-time
# options and which therefore has to be built four times.
#
# Usage:  tools/bii/setup.sh        (idempotent; skips what is there)
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
BII_HOME=${MM_BII_HOME:-$REPO/bii}
mkdir -p "$BII_HOME"
cd "$BII_HOME"

ROM_URL=https://archive.org/download/mac_rom_archive_-_as_of_8-19-2011/mac_rom_archive_-_as_of_8-19-2011.zip
ROM_MEMBER='F1ACAD13 - Quadra 610,650,maybe 800.ROM'
ROM_SHA=05ad753fb594e656cf078023ec189e09e2a7655a780de993b75b8c51ed6b09ca

# Mac OS 8.1 with the System Folder already blessed.  Installing it
# instead would mean driving an Installer through a GUI on a machine that
# has to boot from a CD first, and the result would be this file.
#
# 2 GB apparent, 231 MB of actual blocks.  Every copy this harness makes
# is --sparse=always for that reason; a dense copy is eight times the
# bytes and none of them are anything.
OS81_URL=https://archive.org/download/mac-os-81-hd.dsk.tar/MacOS81HD.dsk.tar.gz
OS81_SHA=0e4820005f926b88419ce913550797cb9fcfda4fe3224ab67e4f54949bf34e2e

check() { echo "$2  $1" | sha256sum -c - >/dev/null 2>&1; }

command -v BasiliskII >/dev/null || {
    echo "setup: BasiliskII is not installed — apt install basilisk2" >&2
    exit 1; }

if [ -e Quadra650.ROM ] && check Quadra650.ROM "$ROM_SHA"; then
    echo "have Quadra650.ROM"
else
    echo "fetching Quadra650.ROM (from a 55 MB collection — one member is used)"
    curl -fsSL -o macroms.zip "$ROM_URL"
    python3 - "$ROM_MEMBER" <<'PY'
import zipfile, sys
open("Quadra650.ROM", "wb").write(zipfile.ZipFile("macroms.zip").read(sys.argv[1]))
PY
    check Quadra650.ROM "$ROM_SHA" || { echo "setup: ROM SHA-256 mismatch" >&2; exit 1; }
    rm -f macroms.zip
fi

if [ -e MacOS81.dsk ]; then
    echo "have MacOS81.dsk"
else
    if [ -e MacOS81HD.dsk.tar.gz ] && check MacOS81HD.dsk.tar.gz "$OS81_SHA"; then
        echo "have MacOS81HD.dsk.tar.gz"
    else
        echo "fetching MacOS81HD.dsk.tar.gz (110 MB)"
        curl -fsSL -o MacOS81HD.dsk.tar.gz.part "$OS81_URL"
        check MacOS81HD.dsk.tar.gz.part "$OS81_SHA" || {
            echo "setup: SHA-256 mismatch for MacOS81HD.dsk.tar.gz" >&2
            exit 1; }
        mv MacOS81HD.dsk.tar.gz.part MacOS81HD.dsk.tar.gz
    fi
    tar xzf MacOS81HD.dsk.tar.gz
    [ -e MacOS81HDBKP.dsk ] || {
        echo "setup: MacOS81HDBKP.dsk did not come out of the archive" >&2
        exit 1; }
    # Sparse, and then the dense original goes.  tar writes every zero
    # byte of a 2 GB volume that holds 231 MB.
    cp --sparse=always MacOS81HDBKP.dsk MacOS81.dsk
    rm -f MacOS81HDBKP.dsk MacOS81HD.dsk.tar.gz
    echo "unpacked MacOS81.dsk"
fi

echo "setup: ready in $BII_HOME"
