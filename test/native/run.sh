#!/bin/sh
# Builds and runs the native tests.
#
# The parsers are compiled for the host against the same ArduinoJson the
# firmware uses, so a change in the library cannot make the test lie.

set -e

ROOT=$(cd "$(dirname "$0")/../.." && pwd)

# The library of the firmware is found wherever the build put it. The name of
# the build changes (there is more than one), the library does not.
ARDUINO_JSON=""
for candidate in "$ROOT"/.pio/libdeps/*/ArduinoJson/src; do
    if [ -d "$candidate" ]; then
        ARDUINO_JSON="$candidate"
        break
    fi
done

if [ -z "$ARDUINO_JSON" ]; then
    echo "ArduinoJson is not in the library dependencies yet. Run 'pio run' first." >&2
    exit 1
fi

# The tests are built in the project itself, not in the temporary folder of
# the system: the work of a test that is cut short is still there to look at.
OUT="$ROOT/test/native/.out"
rm -rf "$OUT"
mkdir -p "$OUT"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/ams_parse_test.cpp" \
    -o "$OUT/ams_parse_test"

"$OUT/ams_parse_test"

# The store of the materials is plain C, and is compiled as C, the way the
# firmware compiles it. The catalogue of the materials is plain C too.
cc -std=c99 -O1 -Wall \
    -I"$ROOT/src" \
    -c "$ROOT/src/xtouch/materials.c" \
    -o "$OUT/materials.o"

cc -std=c99 -O1 -Wall \
    -I"$ROOT/src" \
    -c "$ROOT/src/xtouch/materials_catalogue.c" \
    -o "$OUT/materials_catalogue.o"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/cloud_test.cpp" \
    "$OUT/materials.o" \
    "$OUT/materials_catalogue.o" \
    -o "$OUT/cloud_test"

"$OUT/cloud_test"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/provision_test.cpp" \
    -o "$OUT/provision_test"

"$OUT/provision_test"

# The secrets of the device live in the store of the secrets and not in the
# files of the device. The test has a store of its own.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/secrets_test.cpp" \
    -o "$OUT/secrets_test"

"$OUT/secrets_test"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/provision_http_test.cpp" \
    -o "$OUT/provision_http_test"

"$OUT/provision_http_test"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/provision_sec1_test.cpp" \
    -o "$OUT/provision_sec1_test"

"$OUT/provision_sec1_test"

# The certificate test needs mbedTLS. The host build of the release is a
# faithful stand-in for the one the firmware links against.
MBEDTLS=$("$ROOT/test/host/mbedtls.sh")

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/provision_net_test.cpp" \
    -o "$OUT/provision_net_test"

"$OUT/provision_net_test"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/provision_portal_test.cpp" \
    -o "$OUT/provision_portal_test"

"$OUT/provision_portal_test"

# The arithmetic of the time of the day.
#
# The device has to know the time of the day: a chip whose clock says the
# first of January of 1970 refuses every certificate of the world.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/time_of_day_test.cpp" \
    "$ROOT/src/xtouch/time_of_day.cpp" \
    -o "$OUT/time_of_day_test"

"$OUT/time_of_day_test"

# The shadow of the screen: the copy of the screen that the portal sends to
# the browser.
cc -std=c99 -O1 -Wall \
    -I"$ROOT/src" \
    -c "$ROOT/src/xtouch/mirror.c" \
    -o "$OUT/mirror.o"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/mirror_test.cpp" \
    "$OUT/mirror.o" \
    -o "$OUT/mirror_test"

"$OUT/mirror_test"

# The page of the portal that holds the filament of the slots. It reads the
# state of the printer and the catalogue of the materials.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/provision_ams_test.cpp" \
    "$ROOT/src/xtouch/types.cpp" \
    "$OUT/materials.o" \
    "$OUT/materials_catalogue.o" \
    -o "$OUT/provision_ams_test"

"$OUT/provision_ams_test"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$MBEDTLS/include" \
    "$ROOT/test/native/provision_cert_test.cpp" \
    -L"$MBEDTLS/library" \
    -lmbedtls -lmbedx509 -lmbedcrypto \
    -o "$OUT/provision_cert_test"

cd "$ROOT"
"$OUT/provision_cert_test"

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$MBEDTLS/include" \
    "$ROOT/test/native/provision_tls_test.cpp" \
    -L"$MBEDTLS/library" \
    -lmbedtls -lmbedx509 -lmbedcrypto \
    -o "$OUT/provision_tls_test"

cd "$ROOT"
"$OUT/provision_tls_test"

# OpenSSL has the last word on the certificate: a certificate that OpenSSL
# cannot read is a certificate no browser will read either.
if command -v openssl > /dev/null 2>&1; then
    openssl x509 -in "$ROOT/test/native/out-cert.pem" -noout -text > /dev/null
    openssl verify -CAfile "$ROOT/test/native/out-cert.pem" "$ROOT/test/native/out-cert.pem"
    openssl pkey -in "$ROOT/test/native/out-key.pem" -noout -check
    echo "openssl accepted the certificate"
fi

# The objects of the plate of the running print: the command that skips them
# and the reading of the answer of Bambuddy about them.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/objects_test.cpp" \
    -o "$OUT/objects_test"

"$OUT/objects_test"

# The addresses of BambuBuddy that the device asks. An address that does not
# exist is answered with "422", and the device cannot tell that from a server
# that is busy.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/bambuddy_paths_test.cpp" \
    -o "$OUT/bambuddy_paths_test"

"$OUT/bambuddy_paths_test"

# The certificate of the maker. The device refuses a file that is not a
# certificate at the door.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/certificate_test.cpp" \
    -o "$OUT/certificate_test"

"$OUT/certificate_test"

# The order of the certificates: which certificate goes on a connection, and
# in which order the device tries them.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/certificate_policy_test.cpp" \
    -o "$OUT/certificate_policy_test"

"$OUT/certificate_policy_test"

# Who is the printer at an address. The address and the serial of the device
# must belong to the same printer: the broker of a printer refuses the client
# that carries the serial of another printer.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/printer_identity_test.cpp" \
    -o "$OUT/printer_identity_test"

"$OUT/printer_identity_test"

# The reading of the answer of a question of HTTP. The device asks the places
# of the internet every ten seconds, and the answer of the server comes in
# pieces.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/http_exchange_test.cpp" \
    -o "$OUT/http_exchange_test"

"$OUT/http_exchange_test"

# The map between the commands of the device and the addresses of the API of
# BambuBuddy. The commands of the device are in the language of the printer,
# and the API has an address of its own for every command.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/bambuddy_command_test.cpp" \
    -o "$OUT/bambuddy_command_test"

"$OUT/bambuddy_command_test"

# The filter of the answer of BambuBuddy. The answer carries the whole of the
# state of the printer, and only the fields the device reads may stay in the
# reader.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/datasource_filter_test.cpp" \
    -o "$OUT/datasource_filter_test"

"$OUT/datasource_filter_test"

# The ask of the small pieces of TLS. The test reads the room of the library
# after the ask, so the ask is not only counted: the room is filled here, and
# the test reads what the library was told.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$MBEDTLS/include" \
    "$ROOT/test/native/tls_frag_test.cpp" \
    "$ROOT/src/xtouch/tls_frag.cpp" \
    -L"$MBEDTLS/library" \
    -lmbedtls -lmbedx509 -lmbedcrypto \
    -o "$OUT/tls_frag_test"

"$OUT/tls_frag_test"

# The rule of the network of the device: the device takes the settings that
# the page stored, and it starts itself again only when the network changed.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/settings_policy_test.cpp" \
    -o "$OUT/settings_policy_test"

"$OUT/settings_policy_test"

# The state of the print in the words of the source. A word that is turned
# into the wrong state puts the screen in a state that is not the state of the
# printer.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/print_state_test.cpp" \
    -o "$OUT/print_state_test"

"$OUT/print_state_test"

# The source that a fetch of the spools uses. A fetch that takes the address
# that is written in the page must not write it into the settings of the
# device: the settings are written by the save of the page and by nothing
# else.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/materials_source_test.cpp" \
    -o "$OUT/materials_source_test"

"$OUT/materials_source_test"

# The list of the updates is written by a script of the build, so it has a
# test of its own.
python3 "$ROOT/test/native/ota_manifest_test.py"

# The version of the build is written by a script of the build too.
python3 "$ROOT/test/native/version_test.py"
