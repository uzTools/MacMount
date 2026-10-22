#!/bin/sh
# build.sh — the shell desk accessory: a DRVR carrying the drag library.
#
# Everything compiled -mpcrel and freestanding, linked twice at two
# addresses and the two images compared — a code resource is loaded
# wherever the heap had room and never relocated, so one absolute address
# is a crash on the day the heap differs.  .data and .bss must be empty.
#
#   sh dragdrop/shell/da/build.sh [-DMM_DRAG_DIAG=1 ...]
#
# Any argument is passed to BOTH halves of the library, which must be
# built with the same flags (dragdrop/README.md).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
LIB=$(cd "$HERE/../.." && pwd)
T=${RETRO68:-/opt/Retro68-build/toolchain}
CC=$T/bin/m68k-apple-macos-gcc
LD=$T/bin/m68k-apple-macos-ld
OC=$T/bin/m68k-apple-macos-objcopy
OD=$T/bin/m68k-apple-macos-objdump
OUT=${OUT:-$LIB/../build/dragshell}
mkdir -p "$OUT"
rm -f "$OUT"/*.o "$OUT"/*.elf "$OUT"/*.drvr

DEFS="$*"
FLAGS="-c -Os -std=c99 -m68000 -mpcrel -ffreestanding -fno-common \
 -ffunction-sections -fdata-sections -fomit-frame-pointer \
 -Wall -Wextra -Werror -Wno-array-bounds --param=min-pagesize=0 \
 -I$HERE -I$LIB $DEFS"

$CC $FLAGS -o "$OUT/shell_da.o" "$HERE/shell_da.c"
$CC $FLAGS -o "$OUT/shell_runtime.o" "$HERE/shell_runtime.c"
$CC $FLAGS -o "$OUT/mm_drag.o" "$LIB/mm_drag.c"
$CC -c -m68000 -I"$HERE" -I"$LIB" $DEFS -o "$OUT/mm_drag_asm.o" "$LIB/mm_drag.S"
$CC -c -m68000 -o "$OUT/shell_da_header.o" "$HERE/shell_da_header.S"

OBJS="$OUT/shell_da_header.o $OUT/mm_drag_asm.o $OUT/mm_drag.o $OUT/shell_da.o $OUT/shell_runtime.o"
$LD -T "$HERE/da.ld" --defsym DA_BASE=0 --gc-sections $OBJS -o "$OUT/da_at_0.elf"
$LD -T "$HERE/da.ld" --defsym DA_BASE=0x40000 --gc-sections $OBJS -o "$OUT/da_at_40000.elf"
$OC -O binary -j .text "$OUT/da_at_0.elf" "$OUT/DragShell.drvr"
$OC -O binary -j .text "$OUT/da_at_40000.elf" "$OUT/moved.drvr"
if ! cmp -s "$OUT/DragShell.drvr" "$OUT/moved.drvr"; then
    echo "build: the image differs when linked elsewhere: an absolute address is in it" >&2
    cmp -l "$OUT/DragShell.drvr" "$OUT/moved.drvr" | head -5 >&2
    exit 1
fi
if $OD -h "$OUT/da_at_0.elf" | awk '$2 ~ /^\.(data|bss)/ && $3 != "00000000" {f=1} END {exit !f}'; then
    echo "build: .data or .bss is not empty: a global in a code resource" >&2
    $OD -h "$OUT/da_at_0.elf" | grep -E "\.(data|bss)" >&2
    exit 1
fi
echo "build: DragShell.drvr, $(wc -c < "$OUT/DragShell.drvr") bytes, position independent"
