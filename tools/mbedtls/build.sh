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
# Only the secure side is built again, and the numbers with it. The cipher of
# AES and of GCM is built again too, in the software of mbedTLS and not with
# the hook of the hardware of the chip: the records of TLS that the device sent
# were measured, and the hardware left the body of the record in the clear, so
# the broker of the printer refused the connection. The certificates and the
# other numbers do not know how long a record of TLS is, so the archives of
# the framework are used as they are. The hooks of the hardware of the chip
# (the cipher of SHA and the source of the random numbers) are part of them
# too, so they keep the exact shape the framework was built with.
#
# The cipher of the software is put in front of the one of the framework when
# the program is linked (tools/mbedtls/platformio_mbedtls.py), so the program
# uses this one and not that one. The shape of the structures of mbedTLS does
# not change: the room of the cipher is pointed at by a pointer, and its size
# is decided by the cipher itself.
#
# The numbers are built again because the numbers of Espressif are the ones of
# the hardware of the chip, and the hardware cannot do the work of a key of
# four thousand and ninety-six bits: the certificate of the instance of
# BambuBuddy has such a key, and the arithmetic of the hardware of the chip
# asks for a piece of two thousand three hundred and eight bytes in one piece
# and takes it without asking whether the memory of the chip is in pieces. The
# arithmetic of the software asks for pieces of a kilobyte and gives an answer
# when there is none, and it gives the same answer as the arithmetic of the
# desk, which is what the certificates of the world are made for.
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

# The fix that the archive carries.
#
# The library of mbedTLS 2.28.7 does not look at the answer of the function
# that makes the room of Montgomery, and a room that could not be made leaves
# the room of the power full of a number that is too big. The answer of the
# power is then wrong, and the certificate of the thing is called bad when the
# truth is that the chip had no room left. The fix makes the library say that
# it had no room.
#
# The fix is made here and not in the sources of the cache, because the cache
# is fetched again from the world when it is missing.
fix_the_room_of_montgomery() {
    BIGNUM="$SOURCE/library/bignum.c"

    if grep -q '^        mbedtls_mpi_get_mont_r2_unsafe(&RR, N);$' "$BIGNUM" 2>/dev/null; then
        echo "The fix of the room of Montgomery is made in bignum.c" >&2
        sed -i.bak 's|^        mbedtls_mpi_get_mont_r2_unsafe(&RR, N);$|        MBEDTLS_MPI_CHK(mbedtls_mpi_get_mont_r2_unsafe(\&RR, N));|' "$BIGNUM"
        rm -f "$BIGNUM.bak"
    fi
}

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

fix_the_room_of_montgomery

# The same flags as the program of the device uses, so that the two agree on
# how a function is called.
CFLAGS="-Os -mlongcalls -ffunction-sections -fdata-sections -fno-jump-tables \
-fstrict-volatile-bitfields -fstack-protector -g0 \
-I$ROOT/include \
-I$HERE/include \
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
-I$SDK/include/xtensa/include \
${XTOUCH_MBEDTLS_EXTRA_FLAGS:-}"

# The name of the configuration of mbedTLS. The quotes belong to the name:
# the file of the configuration is included by its name.
CONFIG_DEFINE='-DMBEDTLS_CONFIG_FILE="mbedtls/esp_config.h"'

# The name of the configuration of the cipher of the software.
#
# The cipher of the chip is taken out of the way for the four files of the
# cipher, and only for them: the shape of the room of the cipher of AES is
# part of the shape of the room of the numbers of the chip, and the room of
# the numbers is part of the shape of the room of the connection of the
# framework. The program and the framework have to agree on that shape, so
# the program keeps the cipher of the chip and the cipher of the software
# lives only in the archive. See tools/mbedtls/include/mbedtls/software_cipher.h.
SOFTWARE_CIPHER_DEFINE='-DMBEDTLS_CONFIG_FILE="mbedtls/software_cipher.h"'

# The files of the secure side. The list is the one of the Makefile of
# mbedTLS (OBJS_TLS), with the sockets of the chip left out: the sockets of
# the framework of Espressif are used, not the ones of mbedTLS.
#
# The numbers are in the list too: the numbers of Espressif are the ones of the
# hardware of the chip, and the hardware cannot do the work of a key of four
# thousand and ninety-six bits (the certificate of the instance of BambuBuddy
# has such a key). The numbers of mbedTLS are used instead, and they come in
# front of the ones of the framework when the program is linked.
SOURCES="debug ssl_cache ssl_cli ssl_ciphersuites ssl_msg ssl_srv ssl_ticket ssl_tls bignum aes gcm cipher cipher_wrap"

# The table of the ciphers has a name of its own.
#
# The table of the framework of Espressif is made for the cipher of the
# hardware of the chip, and it is in the program for the parts of the
# framework that need it (the numbers of the OIDs). The table of the project
# is the one of mbedTLS, and it is the one that the program uses: the GCM of
# mbedTLS is built on top of the table (it takes the AES of the table and
# makes the mode of GCM with it), so a table of the hardware would make the
# cipher of the software go through the hardware again.
#
# The two names are apart so that the two tables can be in the same program.
TABLE_NAMES="-Dmbedtls_cipher_definitions=xtouch_cipher_definitions \
-Dmbedtls_cipher_supported=xtouch_cipher_supported"

echo "Building the secure side of mbedTLS $VERSION for the chip..." >&2

mkdir -p "$BUILD/obj" "$BUILD/lib"
rm -f "$BUILD/obj"/*.o

for name in $SOURCES; do
    # The table of the ciphers and the room of the ciphers have to be built
    # together: the table says how big the room of the cipher is, and the
    # room of the cipher is the one of the table.
    EXTRA=""
    CONFIG="$CONFIG_DEFINE"
    case "$name" in
        cipher|cipher_wrap)
            # The table of the ciphers and the room of the ciphers are built
            # with the cipher of the software: the table says how big the room
            # of the cipher is, and the room of the cipher is the one of the
            # table.
            EXTRA="$TABLE_NAMES"
            CONFIG="$SOFTWARE_CIPHER_DEFINE"
            ;;
        aes|gcm)
            # The cipher of the software of mbedTLS, with its own shape of the
            # room of the cipher. The room of the connection of the framework
            # keeps the shape of the cipher of the chip.
            CONFIG="$SOFTWARE_CIPHER_DEFINE"
            ;;
    esac

    $CC $CFLAGS $EXTRA "$CONFIG" -c "$SOURCE/library/$name.c" -o "$BUILD/obj/$name.o" || {
        echo "The build of $name.c failed." >&2
        exit 1
    }
done

rm -f "$BUILD/lib/libmbedtls_2.a"
$AR rcs "$BUILD/lib/libmbedtls_2.a" "$BUILD/obj"/*.o

echo "$BUILD/lib"
