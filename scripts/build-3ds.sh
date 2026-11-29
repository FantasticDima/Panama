#!/bin/sh
# Build the complete J2ME Loader .3dsx:
#   1. compile the Java class library (javac 1.4 class files, JDK 8)
#   2. embed it into the runtime as build/3ds-data/classlib.bin
#   3. build the 3DS executable with devkitARM
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)

export PATH="/c/Program Files/Eclipse Adoptium/jdk-8.0.504.1-hotspot/bin:$PATH"
JAVAC="javac -nowarn -Xlint:-options -encoding UTF-8 -source 1.4 -target 1.4"

echo "=== 1/3 class library ==="
unset DEVKITARM DEVKITPRO
make -C vendor/nano-java classlib JAVAC="$JAVAC"

echo "=== 2/3 embed class library ==="
mkdir -p vendor/nano-java/build/3ds-data
cp vendor/nano-java/build/classlib.jar vendor/nano-java/build/3ds-data/classlib.bin
ls -l vendor/nano-java/build/3ds-data/classlib.bin

echo "=== 3/3 3DS executable ==="
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=/opt/devkitpro/devkitARM
make -C vendor/nano-java/platform/3ds -j4

mkdir -p output
cp vendor/nano-java/platform/3ds/j2me-3ds.3dsx output/
cp vendor/nano-java/platform/3ds/j2me-3ds.smdh output/
ls -l output/j2me-3ds.3dsx output/j2me-3ds.smdh
echo "OK"
