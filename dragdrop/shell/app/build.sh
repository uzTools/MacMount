#!/bin/sh
# build.sh — the shell application: the drag library in an app.
#
# The app code is compiled with an A5 world (no -mpcrel); the library's
# two halves are compiled -mpcrel and keep their state PC-relative,
# because the trap patches run in the Finder's A5 world and not this
# one.  Both coexist in one CODE resource; the library is compiled WITHOUT
# -ffunction-sections so its code and the state in mm_drag.S stay one
# contiguous blob within PC-relative reach.
#
#   sh dragdrop/shell/app/build.sh [-DMM_DRAG_DIAG=1 ...]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
LIB=$(cd "$HERE/../.." && pwd)
T=${RETRO68:-/opt/Retro68-build/toolchain}
CC=$T/bin/m68k-apple-macos-gcc
REZ=$T/bin/Rez
REZTPL=$T/RIncludes
OUT=${OUT:-$LIB/../build/dragshell-app}
mkdir -p "$OUT"
rm -f "$OUT"/*.o "$OUT"/*.code.bin "$OUT"/*.bin

DEFS="$*"
APPFLAGS="-c -Os -std=c99 -m68000 --param=min-pagesize=0 \
 -Wall -Wextra -Wno-array-bounds -Wno-pointer-sign -I$HERE -I$LIB $DEFS"
# The library halves: -mpcrel, one text blob each (no -ffunction-sections).
LIBFLAGS="-c -Os -std=c99 -m68000 -mpcrel -ffreestanding -fno-common \
 -Wall -Wextra -Wno-array-bounds -Wno-pointer-sign -I$HERE -I$LIB $DEFS"

$CC $APPFLAGS -o "$OUT/shell_app.o" "$HERE/shell_app.c"
$CC $LIBFLAGS -o "$OUT/mm_drag.o" "$LIB/mm_drag.c"
$CC -c -m68000 -I"$HERE" -I"$LIB" $DEFS -o "$OUT/mm_drag_asm.o" "$LIB/mm_drag.S"

# Link as a Retro68 application: the library objects FIRST so their text
# leads the CODE resource and every PC-relative reach inside them is short.
$CC -o "$OUT/DragShellApp.code.bin" \
    "$OUT/mm_drag_asm.o" "$OUT/mm_drag.o" "$OUT/shell_app.o"

$REZ -I"$REZTPL" "$T/RIncludes/Retro68APPL.r" "$HERE/shell_app.r" \
    --copy "$OUT/DragShellApp.code.bin" \
    -o "$OUT/DragShellApp.bin" -t APPL -c "DgSh"
echo "build: DragShellApp.bin, $(wc -c < "$OUT/DragShellApp.bin") bytes"
