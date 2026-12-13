#!/bin/sh
set -eu
cd "$(dirname "$0")/../vendor/nano-java"
export PATH="/c/Program Files/Eclipse Adoptium/jdk-8.0.504.1-hotspot/bin:$PATH"
JAVAC="javac -nowarn -Xlint:-options -encoding UTF-8 -source 1.4 -target 1.4"
make classlib JAVAC="$JAVAC"
make host BUILD=build/loopback LAN_TEST=1
$JAVAC -bootclasspath build/classlib.jar -extdirs "" -d build/loopback tests/lan/TestLan.java
timeout 20 build/loopback/host/nanojava --classlib build/classlib.jar -cp build/loopback -main TestLan
