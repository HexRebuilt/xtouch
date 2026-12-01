#!/usr/bin/env bash
#
# Builds the harness of the user interface and runs it, for both builds of
# the device.
#
# The two builds of the device are the same program with a different cut of
# the flash. The only thing the user sees of that difference is the switch
# for the updates: the build that cannot update itself over the air does not
# offer it. Both are looked at here.
#
# Usage:
#   ./test/host/ui/run.sh

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

echo "the build that can update itself over the air"
"$HERE/build.sh"
"$HERE/out/ui_test"

echo
echo "the build that cannot update itself over the air"
XT_HOST_OTA_SUPPORTED=0 "$HERE/build.sh"
"$HERE/out-no-ota/ui_test"
