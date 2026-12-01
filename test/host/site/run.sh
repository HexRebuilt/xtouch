#!/bin/sh
# Builds the page that flashes the device, the same way the build on the
# server does it, and checks it.
#
# The build of the firmware has to be there:
#   pio run -e xtouch28-ota
#   pio run -e xtouch28-full

set -e

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
OUT="$HERE/out"
SITE="$OUT/site"

# The address the page is served from. It is only used to check that the
# list of the updates points at this page.
ADDRESS=${1:-https://example.org/xtouch}

rm -rf "$OUT"
mkdir -p "$SITE"

for build in xtouch28-ota xtouch28-full; do
    if [ ! -d "$ROOT/dist/$build" ]; then
        echo "The build $build is not there. Run 'pio run -e $build' first." >&2
        exit 1
    fi

    # The server puts every build in a folder of its own and then gives
    # those folders the names of the builds.
    mkdir -p "$SITE/firmware-$build"
    cp -R "$ROOT/dist/$build/." "$SITE/firmware-$build/"
done

cp "$ROOT/webflash/index.html" "$SITE/index.html"

for folder in "$SITE"/firmware-*; do
    name=$(basename "$folder" | sed 's/^firmware-//')
    mkdir -p "$SITE/$name"
    cp -R "$folder/." "$SITE/$name/"
done

rm -rf "$SITE"/firmware-*

python3 "$ROOT/scripts/write-ota-manifest.py" "$SITE" "$ADDRESS"

python3 "$HERE/site_test.py" "$SITE" "$ADDRESS"
