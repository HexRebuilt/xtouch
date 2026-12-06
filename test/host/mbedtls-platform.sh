#!/bin/sh
# Builds mbedTLS for the host with the hook of the memory.
#
# The probe of the handshake of TLS has to know every piece of memory the
# library asks for. mbedTLS can be told where to get it, but only when it is
# built with MBEDTLS_PLATFORM_MEMORY. This build is a second one: the build
# of the tests stays as it is.

set -e

CACHE=$(cd "$(dirname "$0")" && pwd)/.cache
SOURCE="$CACHE/mbedtls-mbedtls-2.28.7"
BUILD="$CACHE/build-2.28.7-platform"

if [ -f "$BUILD/library/libmbedtls.a" ]; then
    echo "$BUILD"
    exit 0
fi

cmake -S "$SOURCE" -B "$BUILD" \
    -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_PROGRAMS=OFF \
    -DENABLE_TESTING=OFF \
    -DCMAKE_C_FLAGS="-DMBEDTLS_PLATFORM_MEMORY" \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 > "$CACHE/cmake-platform.log" 2>&1

cmake --build "$BUILD" -j8 >> "$CACHE/cmake-platform.log" 2>&1

mkdir -p "$BUILD/include"
cp -R "$SOURCE/include/mbedtls" "$BUILD/include/"

echo "$BUILD"
