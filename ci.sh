#!/bin/sh
# ci.sh — everything that must be green before a commit.
#
#   0. the documentation still points at things that exist — cheap, so
#      it runs first
#   1. fixtures regenerate byte-identically (they are committed; this
#      proves the script that made them still makes them)
#   2. host tests under ASan + UBSan + the alignment sanitizer
#   3. host tests as 32-bit, where long is 32 bits like the target's
#   4. the whole suite on big-endian 32-bit m68k, under qemu-m68k, and
#      the MOOF decoder's 68000 assembly against its C on every real MOOF
#   5. the m68k cross build: the driver, its invariants, and a link of
#      the whole core against nothing at all
#   6. the Macintosh applications, which nothing else here compiles
#
# The alignment sanitizer is not optional here.  The 68000 raises an
# address error on a misaligned word or long access, and x86 does not, so
# it is the only thing on this machine that fails the way the target
# would.

set -e
cd "$(dirname "$0")"

fail() { echo "CI: FAILED: $*" >&2; exit 1; }

# finderdrop/ is FinderDrop, a submodule built at its latest main
# (MM_FINDERDROP=pinned keeps the pin: a release).  Said again at the end
# so it is not scrolled away, and staged there once everything is green.
FDROP_STATUS=$(sh tools/finderdrop_update.sh) || fail "FinderDrop submodule"
echo "$FDROP_STATUS"

echo "=== documentation points at things that exist ==="
python3 tools/check_docs.py || fail "documentation checks"

# The control panel's own icons are ours, drawn by a script, and need
# nothing fetched: checked everywhere.
echo "=== the control panel's icons are what the script draws ==="
python3 tools/make_cdev_icons.py --check || fail "mac/mm_cdev_icons.r is stale"

# And the icons of a mounted image, black and white for the driver and
# colour for the panel, the same way (decision 54).
echo "=== the drive icons are what the script draws ==="
python3 tools/make_drive_icons.py --check || fail "the drive icons are stale"

# The row icons are Apple's, generated out of a Mac OS 9.2.2 System
# Resources file by tools/make_icons.py.  That file is Apple's and is not
# in this repository, so the check runs only where the emulator's disk
# image has been fetched — and where it has, a hand-edited mm_icons.h
# fails here rather than shipping.
echo "=== the row icons still come out of Apple's families ==="
if [ -f qemu/MacOS922.iso ]; then
    python3 tools/make_icons.py --check || fail "mac/mm_icons.h is stale"
else
    echo "    (no qemu/MacOS922.iso; skipped)"
fi

echo "=== fixtures are reproducible ==="
rm -rf build/fixture-check
mkdir -p build/fixture-check
python3 tools/make_fixtures.py build/fixture-check >/dev/null \
    || fail "fixture generation"
for f in fixtures/*; do
    # fixtures/real/ is a directory of files other people's software wrote,
    # fetched by tools/get_real_samples.py and never generated here.
    [ -f "$f" ] || continue
    name=$(basename "$f")
    [ -f "build/fixture-check/$name" ] \
        || fail "make_fixtures.py no longer produces $name"
    cmp -s "$f" "build/fixture-check/$name" \
        || fail "$name differs from what make_fixtures.py produces"
done
echo "    $(ls fixtures | wc -l) fixtures match"

echo "=== host tests: ASan + UBSan + alignment ==="
make clean >/dev/null
make BUILD=build/san \
     CFLAGS="-O1 -g -fsanitize=address,undefined,alignment -fno-sanitize-recover=all" \
     test || fail "sanitizer build"

echo "=== host tests: 32-bit ==="
if echo 'int main(void){return 0;}' | gcc -m32 -x c - -o /dev/null 2>/dev/null; then
    make BUILD=build/m32 CFLAGS="-O2 -g -m32" test || fail "32-bit tests"
else
    echo "    (no 32-bit multilib; skipped)"
fi

echo "=== core on big-endian m68k, under qemu ==="
if command -v m68k-linux-gnu-gcc >/dev/null && command -v qemu-m68k >/dev/null; then
    make m68ktest || fail "m68k tests"
    echo "=== the MOOF data field's assembly against its C ==="
    make moofsame || fail "MOOF assembly differs from the C"
else
    echo "    (no m68k-linux toolchain or qemu-m68k; skipped)"
fi

echo "=== m68k cross build ==="
make m68k || fail "m68k build"

# The two applications -- MMProbe and MMLog -- are built by CMake out of
# mac/, and until this line nothing in CI compiled them.  A change to a
# core signature therefore broke mm_probe.c and said nothing: the host
# tests were green, the cross build was green, and the breakage surfaced
# an hour later when the probe was wanted for a machine run.  Six
# seconds, cold, against that.
#
# `make macapp` builds `m68k` first, so it is the last step rather than a
# replacement for the one above: that one has the driver's invariant
# checks and prints them.
echo "=== the Macintosh applications ==="
make macapp >/dev/null || fail "the Macintosh applications"
for app in build-mac/MMProbe.bin build-mac/MMLog.bin; do
    [ -s "$app" ] || fail "$app is missing or empty"
done
echo "    MMProbe and MMLog built"

echo
echo "$FDROP_STATUS"
# Green: the FinderDrop that was built is the pin the next commit records.
if [ "$(git -C finderdrop rev-parse HEAD)" != "$(git ls-files -s finderdrop | awk '{print $2}')" ]; then
    git add finderdrop || fail "staging the FinderDrop pin"
    echo "FinderDrop: the pin is staged at $(git -C finderdrop rev-parse --short HEAD); commit it"
fi
echo "CI: all green"
