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

# The cipher of the records of TLS.
#
# The device sent the body of its record of TLS in the clear, so the broker of
# the printer refused the connection. The cause was the cipher of the hardware
# of the chip. The test says that the cipher of the software is right for a
# body of 60 bytes, which is the length of the MQTT CONNECT of the device,
# and that the configuration of the project does not take the cipher of the
# hardware.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$MBEDTLS/include" \
    -DXTOUCH_REPO_ROOT="\"$ROOT\"" \
    "$ROOT/test/native/cipher_test.cpp" \
    -o "$OUT/cipher_test" \
    "$MBEDTLS/library/libmbedcrypto.a"

"$OUT/cipher_test"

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

# The room of the small pieces of mbedTLS.
#
# The test needs the library with the hook of the memory: the library has to
# ask the room of the chip for its pieces, the way it does on the device.
MBEDTLS_PLATFORM=$("$ROOT/test/host/mbedtls-platform.sh")

g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$MBEDTLS_PLATFORM/include" \
    -DMBEDTLS_PLATFORM_MEMORY \
    "$ROOT/test/native/tls_room_test.cpp" \
    "$ROOT/src/xtouch/tls_room.cpp" \
    -L"$MBEDTLS_PLATFORM/library" \
    -lmbedtls -lmbedx509 -lmbedcrypto \
    -o "$OUT/tls_room_test"

cd "$ROOT"
"$OUT/tls_room_test"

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

# The address of the instance of BambuBuddy and its key. The two are taken
# as one piece: a reader that took them at two different moments could get
# the address of one instance and the key of another one.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/instance_pair_test.cpp" \
    -o "$OUT/instance_pair_test"

"$OUT/instance_pair_test"

# The filament commands that the page of the setup kept. The printer is put on
# hold while a browser is on the page, and a command of the page cannot go out:
# it is kept and it goes out when the printer is reached again.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/pending_filament_test.cpp" \
    -o "$OUT/pending_filament_test"

"$OUT/pending_filament_test"

# The words of a refusal of the instance. A number is nothing that a user can
# do anything about.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/refusal_words_test.cpp" \
    -o "$OUT/refusal_words_test"

"$OUT/refusal_words_test"

# The list of the printers of the account of BambuBuddy. The answer carries
# every field of every printer of the account, and only the number and the
# serial of the printer may stay in the reader.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/printers_list_test.cpp" \
    -o "$OUT/printers_list_test"

"$OUT/printers_list_test"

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

# The packet of MQTT goes out in one piece.
#
# The library of MQTT writes a packet in three pieces, and the bridge of
# BambuBuddy closes the connection when the packet comes in pieces.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/outgoing_buffer_test.cpp" \
    -o "$OUT/outgoing_buffer_test"

"$OUT/outgoing_buffer_test"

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

# The information of the filaments: what the printer says about its spools
# and what the instance of BambuBuddy says about them. The two answers are
# put together, and the newer one only fills what the older one does not say.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/ams_inventory_test.cpp" \
    -o "$OUT/ams_inventory_test"

"$OUT/ams_inventory_test"

# The room of the pieces of the network.
#
# The network of the chip copies every message it sends into a piece of
# memory of 1536 bytes, and the memory of the chip is in bits when the printer
# is connected. The room of the network keeps the pieces of the network out of
# the memory of the chip.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/net_room_test.cpp" \
    -o "$OUT/net_room_test"

"$OUT/net_room_test"

# The rules of the reliability of the device: the watch of the quietness and
# the ladder of the healing. They are pure, so they are tested without the
# hardware — and the breakage of the flat ten-second watch is pinned here, so
# the next hand cannot bring it back by accident.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    "$ROOT/test/native/reliability_test.cpp" \
    -o "$OUT/reliability_test"

"$OUT/reliability_test"

# The robustness of the reading of the printer: the broken shapes are turned
# away at the door, the strange shapes are survived, and the room of the units
# is never written past. The parser is the real one of the firmware.
g++ -std=c++14 -O1 -Wall \
    -I"$ROOT/src" \
    -I"$ARDUINO_JSON" \
    -DARDUINOJSON_ENABLE_STD_STRING=0 \
    -DARDUINOJSON_ENABLE_ARDUINO_STRING=0 \
    "$ROOT/test/native/parse_robustness_test.cpp" \
    -o "$OUT/parse_robustness_test"

"$OUT/parse_robustness_test"

# The list of the updates is written by a script of the build, so it has a
# test of its own.
python3 "$ROOT/test/native/ota_manifest_test.py"

# The version of the build is written by a script of the build too.
python3 "$ROOT/test/native/version_test.py"
