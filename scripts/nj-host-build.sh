#!/bin/sh
# Build the vendored Nano Java host runtime and class library on Windows/MSYS2.
set -e
cd "$(dirname "$0")/../vendor/nano-java"

export PATH="/c/Program Files/Eclipse Adoptium/jdk-8.0.504.1-hotspot/bin:$PATH"
unset DEVKITARM DEVKITPRO
export JAVAC="javac -nowarn -Xlint:-options -encoding UTF-8 -source 1.4 -target 1.4"

make classlib host -j4
echo "--- artifacts ---"
ls -l build/classlib.jar build/host/nanojava
