#!/bin/sh
#
# Builds the secure side of mbedTLS for the chip of the device.
#
# The device holds two secure connections at the same time: the page of the
# setup (the portal) and the connection with the printer (MQTT over TLS). The
# library that comes with the framework of Espressif gives every connection
# two buffers of 16 717 bytes, and the two of them do not fit in the memory of
# the chip next to the network of the WiFi and the stacks of the tasks.
#
# So the secure side is built again, for the same chip, with the same version
# of mbedTLS (2.28.7) and the same configuration of Espressif, but with a
# shorter record of TLS. See docs/TLS-MEMORY.md.
#
# Only the secure side is built again. The cipher, the numbers and the
# certificates do not know how long a record of TLS is, so the archives of the
# framework are used as they are. The hooks of the hardware of the chip (the
# cipher of AES, of SHA and of GCM, and the source of the random numbers) are
# part of them too, so they keep the exact shape the framework was built with.
#
# The result is one archive, libmbedtls_2.a. It is put in front of the archive
# of the framework when the program is linked (tools/mbedtls/platformio_mbedtls.py),
# so the program uses this one and not that one.
#
# The build needs the network the first time: the sources of mbedTLS are
# fetched and kept in tools/mbedtls/.cache/.

set -e

HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)

VERSION=2.28.7
CACHE="$HERE/.cache"
SOURCE="$CACHE/mbedtls-$VERSION"
BUILD="$CACHE/build-$VERSION"

# The framework of Espressif and the compiler of the chip.
FRAMEWORK=${XTOUCH_FRAMEWORK:-}
if [ -z "$FRAMEWORK" ]; then
    FRAMEWORK=$(ls -d "$HOME"/.platformio/packages/framework-arduinoespressif32@3.* 2>/dev/null | head -1)
fi
if [ ! -d "$FRAMEWORK/tools/sdk/esp32" ]; then
    echo "The framework of Espressif is not there: $FRAMEWORK" >&2
    exit 1
fi

SDK="$FRAMEWORK/tools/sdk/esp32"
TOOLCHAIN=${XTOUCH_TOOLCHAIN:-$HOME/.platformio/packages/toolchain-xtensa-esp32/bin}
CC="$TOOLCHAIN/xtensa-esp32-elf-gcc"
AR="$TOOLCHAIN/xtensa-esp32-elf-ar"

if [ ! -x "$CC" ]; then
    echo "The compiler of the chip is not there: $CC" >&2
    exit 1
fi

# The settings of the chip. The build of the program uses the one of the
# "dio_qspi" folder; the settings of mbedTLS are the same in all of them.
SDKCONFIG=""
for folder in "$SDK"/*/include; do
    if [ -f "$folder/sdkconfig.h" ]; then
        SDKCONFIG="$folder"
        break
    fi
done
if [ -z "$SDKCONFIG" ]; then
    echo "The settings of the chip are not there: $SDK" >&2
    exit 1
fi

# The sources of mbedTLS.
if [ ! -d "$SOURCE" ]; then
    mkdir -p "$CACHE"
    echo "mbedTLS $VERSION is not in the cache yet, fetching it..." >&2
    curl -sL -o "$CACHE/mbedtls.tar.gz" \
        "https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/mbedtls-$VERSION.tar.gz"
    tar xzf "$CACHE/mbedtls.tar.gz" -C "$CACHE"
    # The archive of GitHub puts the sources in a folder of its own name.
    mv "$CACHE/mbedtls-mbedtls-$VERSION" "$SOURCE"
fi

# The same flags as the program of the device uses, so that the two agree on
# how a function is called.
CFLAGS="-Os -mlongcalls -ffunction-sections -fdata-sections -fno-jump-tables \
-fstrict-volatile-bitfields -fstack-protector -g0 \
-I$ROOT/include \
-I$SDK/include/mbedtls \
-I$SDK/include/mbedtls/mbedtls/include \
-I$SDK/include/mbedtls/port/include \
-I$SDKCONFIG \
-I$SDK/include/soc/include \
-I$SDK/include/soc/esp32/include \
-I$SDK/include/esp_hw_support/include \
-I$SDK/include/esp_hw_support/include/soc/esp32 \
-I$SDK/include/hal/include \
-I$SDK/include/hal/esp32/include \
-I$SDK/include/esp_common/include \
-I$SDK/include/esp_system/include \
-I$SDK/include/esp_rom/include \
-I$SDK/include/esp32/include \
-I$SDK/include/xtensa/include"

# The name of the configuration of mbedTLS. The quotes belong to the name:
# the file of the configuration is included by its name.
CONFIG_DEFINE='-DMBEDTLS_CONFIG_FILE="mbedtls/esp_config.h"'

# The files of the secure side. The list is the one of the Makefile of
# mbedTLS (OBJS_TLS), with the sockets of the chip left out: the sockets of
# the framework of Espressif are used, not the ones of mbedTLS.
SOURCES="debug ssl_cache ssl_cli ssl_ciphersuites ssl_msg ssl_srv ssl_ticket ssl_tls"

echo "Building the secure side of mbedTLS $VERSION for the chip..." >&2

mkdir -p "$BUILD/obj" "$BUILD/lib"
rm -f "$BUILD/obj"/*.o

for name in $SOURCES; do
    $CC $CFLAGS "$CONFIG_DEFINE" -c "$SOURCE/library/$name.c" -o "$BUILD/obj/$name.o" || {
        echo "The build of $name.c failed." >&2
        exit 1
    }
done

rm -f "$BUILD/lib/libmbedtls_2.a"
$AR rcs "$BUILD/lib/libmbedtls_2.a" "$BUILD/obj"/*.o

echo "$BUILD/lib"
