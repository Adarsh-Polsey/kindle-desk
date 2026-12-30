#!/bin/sh
# Builds a static program for the Kindle 4 (ARMv7, kernel 2.6.31) and, with `host`, the same
# program and the screen tests for this computer. Files that did not change are not compiled again.
set -e
cd "$(dirname "$0")"
ZIG="${ZIG:-$(command -v zig || ls -d "$HOME"/.local/opt/zig-*/zig 2>/dev/null | tail -1)}"
[ -x "$ZIG" ] || { echo "Zig not found: set ZIG=/path/to/zig"; exit 1; }
SRC="$(ls src/*.c) third_party/monocypher.c"
FLAGS="-std=c23 -D_GNU_SOURCE -Isrc -Ithird_party -Wall -Wextra -Wno-unused-parameter"
if [ "$1" = host ]; then
    OUT=build/host FLAGS="-g -O1 -fsanitize=undefined $FLAGS" SRC="$SRC test/ui_test.c"
else
    OUT=build/kindle FLAGS="-target arm-linux-musleabihf -mcpu=cortex_a8 -Os $FLAGS"
fi
mkdir -p "$OUT"

OBJ=
JOBS=
for c in $SRC; do
    o="$OUT/$(basename "$c" .c).o"
    if [ ! -f "$o" ] || [ -n "$(find "$c" src/*.h third_party/*.h fonts build.sh -newer "$o" | head -1)" ]; then
        rm -f "$o"
        "$ZIG" cc -c $FLAGS "$c" -o "$o" &
        JOBS="$JOBS $!"
    fi
    case "$c" in src/main.c | test/*) ;; *) OBJ="$OBJ $o" ;; esac
done
for j in $JOBS; do wait "$j"; done

if [ "$1" = host ]; then
    "$ZIG" cc -fsanitize=undefined $OBJ "$OUT/main.o" -o build/desk-host
    "$ZIG" cc -fsanitize=undefined $OBJ "$OUT/ui_test.o" -o build/ui-test
    ls -la build/desk-host build/ui-test
else
    "$ZIG" cc -target arm-linux-musleabihf -mcpu=cortex_a8 -Os -static -s $OBJ "$OUT/main.o" -o build/desk
    ls -la build/desk
fi
