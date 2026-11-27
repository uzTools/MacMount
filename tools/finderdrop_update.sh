#!/bin/sh
# tools/finderdrop_update.sh — build against FinderDrop's latest main.
#
# finderdrop/ is a submodule of https://github.com/uzTools/FinderDrop.
# Every FinderDrop commit is tested where it is made, so every MacMount
# build takes its latest main (the maintainer's ruling of 2026-11-27):
# this fetches main and checks it out in finderdrop/.  ci.sh then stages
# the new pin once everything is green, so the commit made after a green
# CI records exactly the FinderDrop that was built and run.
#
#   MM_FINDERDROP=pinned   keep the pin in the index: what a release uses,
#                          so that dist/ is built from the committed pin
#                          and never from a fetch (CLAUDE.md, "Cutting a
#                          release").
#
# GitHub out of reach is not a failure: the build goes on at the pin and
# says so.  Prints one report line or more; exit status 0 unless the
# checkout itself fails.

cd "$(dirname "$0")/.." || exit 1

git submodule update --init finderdrop || exit 1
pin=$(git ls-files -s finderdrop | awk '{print $2}')
short=$(printf '%.7s' "$pin")

if [ "${MM_FINDERDROP:-}" = pinned ]; then
    echo "FinderDrop: at the pin $short (MM_FINDERDROP=pinned)"
    exit 0
fi
if [ -n "$(git -C finderdrop status --porcelain)" ]; then
    echo "FinderDrop: finderdrop/ has local changes; built as it is, at the pin $short"
    exit 0
fi

# DNS on this machine drops lookups now and then; try a few times before
# building at the pin instead.
tip=
for wait in 0 2 5; do
    sleep "$wait"
    if timeout 30 git -C finderdrop fetch -q origin main 2>/dev/null; then
        tip=$(git -C finderdrop rev-parse FETCH_HEAD)
        break
    fi
done
if [ -z "$tip" ]; then
    echo "FinderDrop: GitHub could not be reached; built at the pin $short, NOT its latest main"
    exit 0
fi
if [ "$tip" = "$pin" ]; then
    echo "FinderDrop: $short, which is its main"
    exit 0
fi
if ! git -C finderdrop merge-base --is-ancestor "$pin" "$tip" 2>/dev/null; then
    echo "FinderDrop: the pin ($short) is NOT on its main — rewritten, or a branch? Built at the pin"
    exit 0
fi
git -C finderdrop checkout -q "$tip" || exit 1
n=$(git -C finderdrop rev-list --count "$pin..$tip")
echo "FinderDrop: built at its main $(printf '%.7s' "$tip"), $n commit(s) past the pin ($short):"
git -C finderdrop log --oneline --no-decorate -20 "$pin..$tip" | sed 's/^/    /'
[ "$n" -gt 20 ] && echo "    ..."
exit 0
