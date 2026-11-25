#!/bin/sh
# tools/finderdrop_status.sh — has FinderDrop moved on since the pin?
#
# finderdrop/ is a submodule pinned to a tested commit of
# https://github.com/uzTools/FinderDrop, and the pin moves only when
# somebody moves it.  This asks GitHub where FinderDrop's main is now and
# says how far the pin is behind it, with the commits in between, so an
# update is seen rather than found by accident.
#
# It reports and never fails: a FinderDrop commit is not a reason for a
# MacMount commit to be refused, and moving the pin is a decision that
# needs a build and a drag run first (VERIFIED.md).  Run by ci.sh; runs
# on its own too.  Exit status is 0 whatever it finds.

cd "$(dirname "$0")/.." || exit 0

# The pin as this tree has it: the superproject's index, so a pin staged
# but not yet committed is the one reported.
pin=$(git ls-files -s finderdrop | awk '{print $2}')
if [ -z "$pin" ]; then
    echo "FinderDrop: no finderdrop submodule in the index; not checked"
    exit 0
fi
short=$(printf '%.7s' "$pin")

# DNS on this machine drops lookups now and then; try a few times before
# saying it could not be checked.
tip=
for wait in 0 2 5; do
    sleep "$wait"
    if timeout 30 git -C finderdrop fetch -q origin main 2>/dev/null; then
        tip=$(git -C finderdrop rev-parse FETCH_HEAD)
        break
    fi
done
if [ -z "$tip" ]; then
    echo "FinderDrop: GitHub could not be reached; pinned at $short, NOT CHECKED against its main"
    exit 0
fi

if [ "$tip" = "$pin" ]; then
    echo "FinderDrop: pinned at $short, which is its main"
    exit 0
fi

if git -C finderdrop merge-base --is-ancestor "$pin" "$tip" 2>/dev/null; then
    n=$(git -C finderdrop rev-list --count "$pin..$tip")
    echo "FinderDrop: UPDATED — its main is $n commit(s) ahead of the pin ($short):"
    git -C finderdrop log --oneline --no-decorate -20 "$pin..$tip" | sed 's/^/    /'
    [ "$n" -gt 20 ] && echo "    ..."
    echo "  To take them: build, run a drag, then"
    echo "    git -C finderdrop checkout $(printf '%.7s' "$tip") && git add finderdrop"
else
    echo "FinderDrop: the pin ($short) is NOT on its main — rewritten, or a branch?"
fi
exit 0
