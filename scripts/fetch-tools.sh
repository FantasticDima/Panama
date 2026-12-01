#!/bin/sh
# Downloads the two optional home-menu tools into tools/.
#
# makerom packs the .cia and bannertool builds the icon and banner. Neither is
# needed for the .3dsx, so they are not vendored: this script fetches the
# official release binaries for the current platform.
#
#   sh scripts/fetch-tools.sh
#
# The downloads land in tools/ (gitignored) and scripts/build-3ds.sh picks
# them up automatically.
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)
DEST="$ROOT/tools"

case "$(uname -s)" in
    MINGW*|MSYS*|CYGWIN*) HOST=win ;;
    Darwin)               HOST=macos ;;
    *)                    HOST=ubuntu ;;
esac

command -v curl >/dev/null 2>&1 || {
    echo "curl is required to download the tools" >&2
    exit 1
}

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

fetch() {
    echo "  $1"
    curl -L --fail --silent --show-error -o "$2" "$1"
}

# The MSYS shell has no unzip, so fall back to PowerShell there.
extract() {
    zip=$1
    dir=$2
    mkdir -p "$dir"
    if command -v unzip >/dev/null 2>&1; then
        unzip -o -q "$zip" -d "$dir"
    elif command -v powershell.exe >/dev/null 2>&1; then
        winzip=$(cygpath -w "$zip")
        windir=$(cygpath -w "$dir")
        powershell.exe -NoProfile -Command \
            "Expand-Archive -Force -LiteralPath '$winzip' -DestinationPath '$windir'"
    else
        echo "cannot unpack $zip: install unzip or run Windows" >&2
        exit 1
    fi
}

mkdir -p "$DEST"

echo "makerom v0.19.0 ($HOST)"
fetch "https://github.com/3DSGuy/Project_CTR/releases/download/makerom-v0.19.0/makerom-v0.19.0-${HOST}_x86_64.zip" \
      "$TMP/makerom.zip"
extract "$TMP/makerom.zip" "$TMP/makerom"
MAKEROM=$(find "$TMP/makerom" -type f \( -name 'makerom' -o -name 'makerom.exe' \) | head -n 1)
if [ -z "$MAKEROM" ]; then
    echo "makerom binary not found in the archive" >&2
    exit 1
fi
cp "$MAKEROM" "$DEST/"

echo "bannertool 1.2.2"
fetch "https://github.com/Epicpkmn11/bannertool/releases/download/v1.2.2/bannertool.zip" \
      "$TMP/bannertool.zip"
extract "$TMP/bannertool.zip" "$TMP/bannertool"
case "$HOST" in
    win)   BANDIR=windows-x86_64 ;;
    macos) BANDIR=mac-x86_64 ;;
    *)     BANDIR=linux-x86_64 ;;
esac
if [ ! -d "$TMP/bannertool/$BANDIR" ]; then
    echo "bannertool/$BANDIR not found in the archive" >&2
    exit 1
fi
cp -R "$TMP/bannertool/$BANDIR" "$DEST/"

chmod +x "$DEST/makerom" "$DEST/makerom.exe" \
         "$DEST/$BANDIR/bannertool" "$DEST/$BANDIR/bannertool.exe" 2>/dev/null || true

echo "done:"
ls -l "$DEST"
