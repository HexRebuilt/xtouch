#!/usr/bin/env bash
#
# Builds the harness of the user interface.
#
# The harness runs the very same code the device runs, on the host, so the
# screens can be looked at before the device is in the hand of the user.
#
# Usage:
#   ./test/host/ui/build.sh

set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../../.." && pwd)"
OUT="$HERE/out"

# The build of the device that cannot update itself over the air has a
# harness of its own, so the screen without the switch can be looked at.
#
#   XT_HOST_OTA_SUPPORTED=0 ./test/host/ui/build.sh
OTA_SUPPORTED="${XT_HOST_OTA_SUPPORTED:-1}"

if [ "$OTA_SUPPORTED" != "1" ]; then
    OUT="$HERE/out-no-ota"
fi

# The library of the firmware is found wherever the build put it. The name of
# the build changes (there is more than one), the library does not.
LVGL=""
for candidate in "$ROOT"/.pio/libdeps/*/lvgl; do
    if [ -d "$candidate/src" ]; then
        LVGL="$candidate"
        break
    fi
done

if [ -z "$LVGL" ]; then
    echo "The user interface library is not there yet. Run 'pio run' once first." >&2
    exit 1
fi

mkdir -p "$OUT"

# The configuration of the user interface of the device, with the parts that
# belong to the device taken out.
python3 - "$ROOT/resources/lv_conf.h" "$OUT/lv_conf.h" "${XT_HOST_LV_MEM_SIZE:-}" <<'PYEOF'
import os
import re
import sys

source = open(sys.argv[1], encoding="utf-8").read()

# The memory of the user interface is the same pool as the one of the
# device, so the harness runs out of memory at the same moment as the
# device does.
assert "#define LV_MEM_CUSTOM 0" in source, "the device has to use the pool of the framework"

# The size of the pool may be changed while the sizes of the screens are
# measured. The device always uses the size of its own file.
if sys.argv[3]:
    source = re.sub(
        r"#define LV_MEM_SIZE \([^)]*\)",
        "#define LV_MEM_SIZE (%sU * 1024U)" % sys.argv[3],
        source)
    print("the pool of the harness is %s kilobytes" % sys.argv[3])
else:
    print("the pool of the harness is the pool of the device")

# A failed allocation has to stop the test, not hang the machine.
source = re.sub(
    r"#define LV_ASSERT_HANDLER_INCLUDE <[^>]+>",
    "#define LV_ASSERT_HANDLER_INCLUDE <assert.h>",
    source)
source = re.sub(
    r"#define LV_ASSERT_HANDLER abort\(\);.*",
    "#define LV_ASSERT_HANDLER assert(0);",
    source)

# The messages of the framework are useful when a screen misbehaves. The
# device keeps them off, so the harness does the same unless it is told
# otherwise.
if os.environ.get("XT_HOST_LV_LOG"):
    source = source.replace("#define LV_USE_LOG 0", "#define LV_USE_LOG 1")
    source = source.replace("#define LV_LOG_LEVEL LV_LOG_LEVEL_USER", "#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN")

open(sys.argv[2], "w", encoding="utf-8").write(source)
print("the configuration of the harness is ready")
PYEOF

# The user interface header holds the screens as plain variables, so the
# common symbols of the compiler let every part of the program share them,
# the same way the compiler of the chip does.
CFLAGS="-std=gnu11 -O1 -Wall -fcommon -Wno-unused-function -Wno-discarded-qualifiers"
CFLAGS="$CFLAGS -I$OUT -I$HERE/stubs -I$HERE -I$ROOT/src -I$LVGL/src"
CFLAGS="$CFLAGS -I$LVGL"
CFLAGS="$CFLAGS -I$LVGL/src/extra/libs/qrcode"

CXXFLAGS="-std=gnu++14 -O1 -Wall -fcommon -Wno-unused-function -Wno-discarded-qualifiers"
CXXFLAGS="$CXXFLAGS -I$OUT -I$HERE/stubs -I$HERE -I$ROOT/src -I$LVGL/src"
CXXFLAGS="$CXXFLAGS -I$LVGL"
CXXFLAGS="$CXXFLAGS -I$LVGL/src/extra/libs/qrcode"

# The extra flags of the person who is chasing a fault.
CFLAGS="$CFLAGS ${XT_HOST_EXTRA_CFLAGS:-}"
CXXFLAGS="$CXXFLAGS ${XT_HOST_EXTRA_CXXFLAGS:-}"
LDFLAGS="${XT_HOST_EXTRA_LDFLAGS:-}"

# Whether this build of the device can update itself over the air. The
# device says the same thing with the same flag.
CFLAGS="$CFLAGS -D XTOUCH_OTA_SUPPORTED=$OTA_SUPPORTED"
CXXFLAGS="$CXXFLAGS -D XTOUCH_OTA_SUPPORTED=$OTA_SUPPORTED"

# The version of the firmware, which the device gets from its own file. It
# comes from the same place the build gets it from, so the harness and the
# device always agree on it.
VERSION=$(python3 -c "import sys; sys.path.insert(0, '$ROOT/scripts'); from version import firmware_version; print(firmware_version())")
printf '#define XTOUCH_FIRMWARE_VERSION "%s"\n' "$VERSION" > "$OUT/version.h"
CFLAGS="$CFLAGS -include $OUT/version.h"
CXXFLAGS="$CXXFLAGS -include $OUT/version.h"

echo "building the user interface library"
find "$LVGL/src" -name "*.c" ! -path "*/extra/libs/ffmpeg/*" ! -path "*/extra/libs/rlottie/*" > "$OUT/lvgl-sources.txt"

OBJECTS="$OUT/obj"
mkdir -p "$OBJECTS"

pids=()
index=0
while read -r source; do
    name=$(echo "$source" | sed "s|$LVGL/src/||; s|/|_|g; s|\.c$|.o|")
    if [ ! -f "$OBJECTS/$name" ] || [ "$source" -nt "$OBJECTS/$name" ] || [ "$OUT/lv_conf.h" -nt "$OBJECTS/$name" ]; then
        (gcc $CFLAGS -c "$source" -o "$OBJECTS/$name") &
        pids+=($!)
        index=$((index + 1))
        if [ $((index % 8)) -eq 0 ]; then
            wait
        fi
    fi
done < "$OUT/lvgl-sources.txt"
wait

echo "building the harness"

# The parts that belong to the device are written in C, so they are built
# the same way: as C, with the common symbols of the compiler.
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_provision.c" -o "$OUT/ui_comp_provision.o"

# The screens of the device.
#
# The way the device changes the screen is the way the portal throws the
# screen away and the way the portal comes back, so the harness uses the
# very same code.
gcc $CFLAGS -c "$ROOT/src/ui/ui_screen.c" -o "$OUT/ui_screen.o"
gcc $CFLAGS -c "$ROOT/src/ui/ui_loaders.c" -o "$OUT/ui_loaders.o"

# The settings screen of the device. It is built as well, so the memory of
# the screen under the portal can be measured: the portal opens over it.
gcc $CFLAGS -c "$ROOT/src/ui/screens/ui_settingsScreen.c" -o "$OUT/ui_settingsScreen.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_settingscomponent.c" -o "$OUT/ui_comp_settingscomponent.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_sidebarcomponent.c" -o "$OUT/ui_comp_sidebarcomponent.o"
gcc $CFLAGS -c "$ROOT/src/ui/fonts/ui_font_xlcd.c" -o "$OUT/ui_font_xlcd.o"
gcc $CFLAGS -c "$ROOT/src/ui/fonts/ui_font_xlcdmin.c" -o "$OUT/ui_font_xlcdmin.o"
gcc $CFLAGS -c "$ROOT/src/ui/fonts/ui_font_xperiments.c" -o "$OUT/ui_font_xperiments.o"

# The screen of the filament with the editor of the AMS on top of it. It is
# the biggest screen of the device, so the memory it takes has to be known.
gcc $CFLAGS -c "$ROOT/src/ui/screens/ui_filamentScreen.c" -o "$OUT/ui_filamentScreen.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_filamentcomponent.c" -o "$OUT/ui_comp_filamentcomponent.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_amseditor.c" -o "$OUT/ui_comp_amseditor.o"
gcc $CFLAGS -c "$ROOT/src/xtouch/materials.c" -o "$OUT/materials.o"
gcc $CFLAGS -c "$ROOT/src/xtouch/materials_catalogue.c" -o "$OUT/materials_catalogue.o"

# The panels that live on the top layer of the device for the whole time the
# device is on.
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_confirmpanel.c" -o "$OUT/ui_comp_confirmpanel.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_hmspanel.c" -o "$OUT/ui_comp_hmspanel.o"

# The screen of the home. It is the screen the device shows most of the
# time, so its size matters as well.
gcc $CFLAGS -c "$ROOT/src/ui/screens/ui_homeScreen.c" -o "$OUT/ui_homeScreen.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_homecomponent.c" -o "$OUT/ui_comp_homecomponent.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_mainscreenstatus.c" -o "$OUT/ui_comp_mainscreenstatus.o"

# The panel of the objects of the plate. It is on the top layer of the
# device, over the screen of the home, and the memory it needs comes out of
# the screen it covers.
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_objectskip.c" -o "$OUT/ui_comp_objectskip.o"

# The screen of the temperatures and the screen of the controls. Every
# screen of the device has to fit in the pool of the screen, so every
# screen of the device is measured.
gcc $CFLAGS -c "$ROOT/src/ui/screens/ui_temperatureScreen.c" -o "$OUT/ui_temperatureScreen.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_temperaturecomponent.c" -o "$OUT/ui_comp_temperaturecomponent.o"
gcc $CFLAGS -c "$ROOT/src/ui/screens/ui_controlScreen.c" -o "$OUT/ui_controlScreen.o"
gcc $CFLAGS -c "$ROOT/src/ui/components/ui_comp_controlcomponent.c" -o "$OUT/ui_comp_controlcomponent.o"

# The screen of the introduction. The device shows it while it starts, so
# the portal opens over it when the device has no network.
gcc $CFLAGS -c "$ROOT/src/ui/screens/ui_introScreen.c" -o "$OUT/ui_introScreen.o"

# The publisher of the status of the printer. The sources of the status fill
# the model of the printer and leave a word here, and the task of the user
# tells the screen. The harness uses the very same code, so the test can see
# whether the numbers of the printer reach the screen.
g++ $CXXFLAGS -c "$ROOT/src/xtouch/status_publish.cpp" -o "$OUT/status_publish.o"

g++ $CXXFLAGS \
    "$HERE/harness.cpp" \
    "$HERE/stubs/platform.cpp" \
    "$HERE/stubs/settings_stubs.cpp" \
    "$HERE/stubs/objects_stubs.cpp" \
    "$HERE/provision_ui_test.cpp" \
    "$OUT/ui_comp_provision.o" \
    "$OUT/ui_screen.o" \
    "$OUT/ui_loaders.o" \
    "$OUT/ui_settingsScreen.o" \
    "$OUT/ui_comp_settingscomponent.o" \
    "$OUT/ui_comp_sidebarcomponent.o" \
    "$OUT/ui_font_xlcd.o" \
    "$OUT/ui_font_xlcdmin.o" \
    "$OUT/ui_font_xperiments.o" \
    "$OUT/ui_filamentScreen.o" \
    "$OUT/ui_comp_filamentcomponent.o" \
    "$OUT/ui_comp_amseditor.o" \
    "$OUT/materials.o" \
    "$OUT/materials_catalogue.o" \
    "$OUT/status_publish.o" \
    "$OUT/ui_comp_confirmpanel.o" \
    "$OUT/ui_comp_hmspanel.o" \
    "$OUT/ui_homeScreen.o" \
    "$OUT/ui_comp_homecomponent.o" \
    "$OUT/ui_comp_mainscreenstatus.o" \
    "$OUT/ui_comp_objectskip.o" \
    "$OUT/ui_temperatureScreen.o" \
    "$OUT/ui_comp_temperaturecomponent.o" \
    "$OUT/ui_controlScreen.o" \
    "$OUT/ui_comp_controlcomponent.o" \
    "$OUT/ui_introScreen.o" \
    "$OBJECTS"/*.o \
    $LDFLAGS -lm -o "$OUT/ui_test"

echo "the harness is ready: $OUT/ui_test"
