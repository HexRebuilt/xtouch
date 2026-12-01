#!/bin/sh
# Builds mbedTLS for the host so the certificate and the TLS server can be
# tested with the very same library the firmware uses.
#
# The device uses mbedTLS 2.28.7, the version that ships with the ESP32
# Arduino core. The headers of that version are byte for byte the same as the
# ones of the release, so a host build of the release is a faithful stand-in.
#
# The build is cached in test/host/.cache and is only done once.

set -e

CACHE=$(cd "$(dirname "$0")" && pwd)/.cache
VERSION=2.28.7
SOURCE="$CACHE/mbedtls-mbedtls-$VERSION"
BUILD="$CACHE/build-$VERSION"

if [ -f "$BUILD/library/libmbedtls.a" ]; then
    echo "$BUILD"
    exit 0
fi

mkdir -p "$CACHE"

# The path of the build is the only thing on the standard output: the caller
# reads it with a command substitution, so anything else printed here would
# become part of the path. The progress goes to the error output instead.

if [ ! -d "$SOURCE" ]; then
    echo "mbedTLS $VERSION is not in the cache yet, fetching it..." >&2
    curl -sL -o "$CACHE/mbedtls.tar.gz" \
        "https://github.com/Mbed-TLS/mbedtls/archive/refs/tags/mbedtls-$VERSION.tar.gz"
    tar xzf "$CACHE/mbedtls.tar.gz" -C "$CACHE"
fi

# The release asks for an older CMake than the one on this machine.
echo "Building mbedTLS $VERSION for the host..." >&2
cmake -S "$SOURCE" -B "$BUILD" \
    -DCMAKE_BUILD_TYPE=Release \
    -DENABLE_PROGRAMS=OFF \
    -DENABLE_TESTING=OFF \
    -DCMAKE_POLICY_VERSION_MINIMUM=3.5 > "$CACHE/cmake.log" 2>&1

cmake --build "$BUILD" -j8 >> "$CACHE/cmake.log" 2>&1

# The build leaves the headers in the source tree, so they are copied next to
# the libraries. A test then only needs one path.
mkdir -p "$BUILD/include"
cp -R "$SOURCE/include/mbedtls" "$BUILD/include/"

echo "$BUILD"
