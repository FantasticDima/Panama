#!/bin/sh
# Run the vendored Nano Java test suite on the host build.
set -u
cd "$(dirname "$0")/../vendor/nano-java"
export PATH="/c/Program Files/Eclipse Adoptium/jdk-8.0.504.1-hotspot/bin:$PATH"
sed -i 's/-source 1\.3 -target 1\.3/-source 1.4 -target 1.4/' tests/run.sh
sed -i 's/-source 1\.3 -target 1\.3/-source 1.4 -target 1.4/' tests/midlets/build.sh
sh tests/run.sh
