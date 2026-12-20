#!/bin/sh
# Compare the current rasterizer to Panama 1.6 without checking out another tree.
set -eu
cd "$(dirname "$0")/.."
dir=vendor/nano-java/src/midp
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
git show "11d9a7fbc1cf8d14f6fcfc8f9efdaec779023533:$dir/mesh.c" > "$work/reference.c"
cc -O2 -I"$dir" -Dgfx_mesh=reference_mesh -Dgfx_vertices=reference_vertices \
    -c "$work/reference.c" -o "$work/reference.o"
cc -O2 -I"$dir" test/mesh_spans.c "$work/reference.o" "$dir/mesh.c" -lm -o "$work/spans"
"$work/spans"
