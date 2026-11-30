#!/bin/sh
# Builds and runs the native test for the AMS payload parser.
#
# The parser is compiled for the host against the same ArduinoJson the
# firmware uses, so a change in the library cannot make the test lie.

set -e

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
ARDUINO_JSON="$ROOT/.pio/libdeps/esp32dev/ArduinoJson/src"

if [ ! -d "$ARDUINO_JSON" ]; then
    echo "ArduinoJson is not in the library dependencies yet. Run 'pio run' first." >&2
    exit 1
fi

OUT=$(mktemp -d)
trap 'rm -rf "$OUT"' EXIT

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/ams_parse_test.cpp" \
    -o "$OUT/ams_parse_test"

"$OUT/ams_parse_test"
