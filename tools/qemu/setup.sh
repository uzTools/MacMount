#!/bin/sh
# setup.sh — one-time fetch for the Mac OS 9.2.2 harness.
#
# The tier above tools/bii/, and the only one that is not a 68000-family
# Macintosh: QEMU's `mac99`, a Power Macintosh G4, running Mac OS 9.2.2
# with the 68K emulator underneath everything of ours.
#
# One file, and no ROM.  A New World Power Macintosh has no ROM chip to
# dump: the Mac OS ROM is a FILE in the System Folder, so OpenBIOS — which
# QEMU ships — is the whole of the firmware and there is nothing here of
# Apple's but the operating system.
#
#   $MM_QEMU_HOME   (default: qemu/ beside this repository's Makefile)
#     MacOS922.iso      a bootable Mac OS 9.2.2 install CD
#
# NOTHING IS INSTALLED, and that is a decision rather than a shortcut.
# The machine boots FROM this CD to a full Finder desktop in under a
# minute.  Installing to a hard disk means driving Drive Setup and Apple
# Software Restore through a GUI, and what that produces is a disk image
# that cannot be pinned by URL and cannot be committed — so the harness
# would stop being a thing a second machine can reproduce, which is the
# property every other setup script here has.  Everything of ours goes on
# a second writable volume that tools/qemu/panel.py builds, and is
# launched by double-clicking it.  tools/qemu/mac99.py has the rest.
#
# Same rules as the other two: fetched by URL, verified by SHA-256, into a
# gitignored directory, and never committed.  It is Apple's software.
#
# QEMU itself is NOT built here — qemu-system-ppc is a distribution
# package (Debian: qemu-system-ppc).
#
# Usage:  tools/qemu/setup.sh        (idempotent; skips what is there)
set -e
REPO=$(cd "$(dirname "$0")/../.." && pwd)
QEMU_HOME=${MM_QEMU_HOME:-$REPO/qemu}
mkdir -p "$QEMU_HOME"
cd "$QEMU_HOME"

# "Mac OS 9.2.2 Universal Install".  Universal because it will boot a
# machine Apple's own retail CD refuses to, which is what makes it boot an
# emulated one; the System on it is Apple's 9.2.2 unmodified.
CD_URL='https://archive.org/download/mac-os-9.2.2-universal-inst/Mac%20OS%209.2.2%20Universal%20Inst.iso'
CD_SHA=66b3f639f468c396f538ee33c1d690ba9eeb6a02c8fb279c3910897dc6dc5ae2

check() { echo "$2  $1" | sha256sum -c - >/dev/null 2>&1; }

command -v qemu-system-ppc >/dev/null || {
    echo "setup: qemu-system-ppc is not installed — apt install qemu-system-ppc" >&2
    exit 1; }

if [ -e MacOS922.iso ] && check MacOS922.iso "$CD_SHA"; then
    echo "have MacOS922.iso"
else
    echo "fetching MacOS922.iso (500 MB)"
    curl -fsSL -o MacOS922.iso.part "$CD_URL"
    check MacOS922.iso.part "$CD_SHA" || {
        echo "setup: SHA-256 mismatch for MacOS922.iso (got $(sha256sum <MacOS922.iso.part | cut -d' ' -f1))" >&2
        echo "setup: the upstream file changed; verify it by hand before trusting it" >&2
        exit 1; }
    mv MacOS922.iso.part MacOS922.iso
fi

echo "setup: ready in $QEMU_HOME"
