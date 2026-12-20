#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
dir=vendor/nano-java/src/midp
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git show "11d9a7fbc1cf8d14f6fcfc8f9efdaec779023533:$dir/gfx.c" > "$work/gfx.c"
sed -n '/^void gfx_fill_triangle(/,/^}/p' "$work/gfx.c" |
    sed 's/^void gfx_fill_triangle/void reference_triangle/' > "$work/reference.h"
sed -n '/^static inline void plot(/,/^}/p; /^void gfx_line(/,/^}/p' "$work/gfx.c" |
    sed 's/^void gfx_line/void reference_line/' >> "$work/reference.h"
cc -O2 -I"$dir" -I"$work" test/triangle_fill.c "$dir/gfx.c" -lm -o "$work/check"
"$work/check"
