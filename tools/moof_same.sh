#!/bin/sh
# moof_same.sh QEMU PREFIX -- run PREFIX_asm and PREFIX_c (tools/moof_same.c)
# over every MOOF in fixtures/real and require the same output.
qemu=$1
prefix=$2
list=$(find -L fixtures/real -iname '*.moof' 2>/dev/null | sort)
if [ -z "$list" ]; then
    echo "    (no MOOF in fixtures/real; nothing to compare)"
    exit 0
fi
find -L fixtures/real -iname '*.moof' -print0 | sort -z \
    | xargs -0 "$qemu" "${prefix}_asm" > "${prefix}_asm.txt" || exit 1
find -L fixtures/real -iname '*.moof' -print0 | sort -z \
    | xargs -0 "$qemu" "${prefix}_c" > "${prefix}_c.txt" || exit 1
cmp "${prefix}_asm.txt" "${prefix}_c.txt" || exit 1
echo "    $(wc -l < "${prefix}_c.txt") track decodes: assembly and C the same"
