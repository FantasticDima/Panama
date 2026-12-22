#!/bin/sh
# Builds the desktop runtime and runs the vendored Nano Java test suite on it.
set -eu
cd "$(dirname "$0")/../vendor/nano-java"
export PATH="/c/Program Files/Eclipse Adoptium/jdk-8.0.504.1-hotspot/bin:$PATH"

# JDK 8 on this machine dropped support for -source 1.3; the class library is
# plain Java 1.4, so build it as 1.4 everywhere.
sed -i 's/-source 1\.3 -target 1\.3/-source 1.4 -target 1.4/' tests/run.sh
sed -i 's/-source 1\.3 -target 1\.3/-source 1.4 -target 1.4/' tests/midlets/build.sh

make classlib host JAVAC="javac -nowarn -Xlint:-options -encoding UTF-8 -source 1.4 -target 1.4"
sh tests/run.sh
