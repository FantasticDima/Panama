#!/bin/sh
# Exercise the 3DS dispatch and framebuffer format using the desktop PAL.
# Run after scripts/nj-host-test.sh (uses its class library and test classes).
set -eu
cd "$(dirname "$0")/../vendor/nano-java"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cc -std=gnu99 -O2 -D_POSIX_C_SOURCE=200809L -DNJ_THREADED_DISPATCH -DNJ_RGB565 \
    src/vm/*.c src/midp/*.c src/audio/*.c src/util/*.c platform/host/*.c \
    -lm -o "$work/runtime"
for name in FieldTest SamplingTest PixelTest GraphicsStateTest MeshTest LoaderTest TestBasics; do
    "$work/runtime" --classlib build/classlib.jar -cp build/tests/classes -main "$name" > "$work/result"
    diff "tests/java/$name.expected" "$work/result"
    echo "PASS RGB565 + threaded dispatch: $name"
done
