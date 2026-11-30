#!/bin/sh
# Builds Panama for the Nintendo 3DS:
#   1. compile the Java class library (javac 1.4 class files, JDK 8)
#   2. embed it into the runtime as build/3ds-data/classlib.bin
#   3. build the executable with devkitARM
#   4. copy the .3dsx / .smdh into output/
#   5. build Panama.cia for the home menu (needs makerom and bannertool)
#
# Step 5 is skipped with a note when makerom or bannertool is unavailable.
# They can be installed on PATH or placed in a supported tools subdirectory.
#
# The icon and banner in platform/3ds/cia are generated art, committed as
# PNG/WAV. Re-run "python scripts/make-art.py" after editing the drawings.
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)

PLATFORM=vendor/nano-java/platform/3ds
CIA=$PLATFORM/cia
ELF=$PLATFORM/Panama.elf

export PATH="/c/Program Files/Eclipse Adoptium/jdk-8.0.504.1-hotspot/bin:$PATH"
JAVAC="javac -nowarn -Xlint:-options -encoding UTF-8 -source 1.4 -target 1.4"

echo "=== 1/5 class library ==="
unset DEVKITARM DEVKITPRO
make -C vendor/nano-java classlib JAVAC="$JAVAC"

echo "=== 2/5 embed class library ==="
mkdir -p vendor/nano-java/build/3ds-data
cp vendor/nano-java/build/classlib.jar vendor/nano-java/build/3ds-data/classlib.bin
ls -l vendor/nano-java/build/3ds-data/classlib.bin

echo "=== 3/5 3DS executable ==="
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=/opt/devkitpro/devkitARM
make -C "$PLATFORM" -j4

echo "=== 4/5 homebrew launcher files ==="
mkdir -p output
cp "$PLATFORM/Panama.3dsx" output/
cp "$PLATFORM/Panama.smdh" output/
ls -l output/Panama.3dsx output/Panama.smdh

# makerom and bannertool are optional: without them the .3dsx is still
# complete and the .cia can be built later.
find_tool() {
    name=$1
    if command -v "$name" >/dev/null 2>&1; then
        command -v "$name"
        return 0
    fi
    for c in "$ROOT/tools/bin/$name" "$ROOT/tools/bin/$name.exe" \
             "$ROOT/tools/$name" "$ROOT/tools/$name.exe" \
             "$ROOT/tools/windows-x86_64/$name.exe" \
             "$ROOT/tools/linux-x86_64/$name" \
             "$ROOT/tools/mac-x86_64/$name"; do
        if [ -x "$c" ]; then
            echo "$c"
            return 0
        fi
    done
    return 1
}

BANNERTOOL=$(find_tool bannertool || true)
MAKEROM=$(find_tool makerom || true)

if [ -n "$BANNERTOOL" ] && [ -n "$MAKEROM" ]; then
    echo "=== 5/5 home menu package ==="
    "$BANNERTOOL" makesmdh -s "Panama" -l "Panama" -p "Dima" \
        -i "$CIA/icon.png" -o "$CIA/icon.icn"
    "$BANNERTOOL" makebanner -i "$CIA/banner.png" -a "$CIA/banner.wav" \
        -o "$CIA/banner.bnr"
    "$MAKEROM" -f cia -o output/Panama.cia -target t -elf "$ELF" \
        -icon "$CIA/icon.icn" -banner "$CIA/banner.bnr" -exefslogo \
        -desc app:2 -rsf "$CIA/Panama.rsf"
    ls -l output/Panama.cia
else
    echo "=== 5/5 skipped: makerom/bannertool not found ==="
    echo "    install both tools or add them to PATH to build output/Panama.cia"
fi

echo "OK"
