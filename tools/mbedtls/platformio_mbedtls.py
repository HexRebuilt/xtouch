"""Puts the configuration of this device in front of the configuration of
Espressif, and the secure side of mbedTLS that is built for this device in
front of the one of the framework.

The device holds two secure connections at the same time: the page of the setup
(the portal) and the connection with the printer (MQTT over TLS). The secure
side that comes with the framework gives every connection two buffers of
16 717 bytes, and the two of them do not fit in the memory of the chip next to
the network of the WiFi and the stacks of the tasks.

So the secure side is built again, for the same chip, with the same version of
mbedTLS and the same configuration of Espressif, but with a shorter record of
TLS. See docs/TLS-MEMORY.md.

Two things have to be done for that:

* the program has to be compiled with the configuration of this device
  (include/mbedtls/esp_config.h) and not with the one of the framework, so
  that the two agree on how long a record of TLS is, and
* the archive that is built again has to come first on the line of the link,
  so that the linker takes the functions from it and not from the archive of
  the framework.

The cipher, the numbers and the certificates are not built again: they do not
know how long a record of TLS is.

The name of the configuration of the framework is "mbedtls/esp_config.h". The
file of this device has that name and stands in its place, because the folder
of this device comes first in the search. The file of the framework is read by
its own path, so the folder of the framework is put on the search here.

This is a script of "pre", so that everything it changes is in place before
the line of the compile is made.
"""

import glob
import os
import subprocess
import sys

Import("env")

env = DefaultEnvironment()

ROOT = env.subst("$PROJECT_DIR")
BUILD = os.path.join(ROOT, "tools", "mbedtls", ".cache", "build-2.28.7", "lib")
ARCHIVE = os.path.join(BUILD, "libmbedtls_2.a")


def framework_of_espressif():
    """The folder of the framework of Espressif that the build uses."""
    packages = os.path.expanduser("~/.platformio/packages")
    found = sorted(glob.glob(os.path.join(packages, "framework-arduinoespressif32@3.*")))
    for folder in found:
        if os.path.isdir(os.path.join(folder, "tools", "sdk", "esp32", "include", "mbedtls")):
            return folder
    return None


def build_the_library():
    """Builds the secure side if it is not there yet."""
    script = os.path.join(ROOT, "tools", "mbedtls", "build.sh")

    print("[xtouch mbedtls] building the secure side for the chip...")
    result = subprocess.run([script], text=True, capture_output=True)
    sys.stdout.write(result.stdout)
    sys.stderr.write(result.stderr)

    if result.returncode != 0:
        raise SystemExit("[xtouch mbedtls] the secure side could not be built")


def the_archive_is_older_than_the_settings():
    """True when the archive was built before the settings of the device.

    The archive is the secure side of the device, built with the settings of
    the device (include/mbedtls/esp_config.h). When the settings change, the
    archive has to be built again, or the program and the archive disagree on
    how long a record of TLS is, and the two of them ask for rooms of memory
    of different sizes.
    """
    if not os.path.exists(ARCHIVE):
        return True

    built = os.path.getmtime(ARCHIVE)

    settings = [
        os.path.join(ROOT, "include", "mbedtls", "esp_config.h"),
        os.path.join(ROOT, "tools", "mbedtls", "include", "mbedtls", "software_cipher.h"),
        os.path.join(ROOT, "tools", "mbedtls", "build.sh"),
    ]

    for path in settings:
        if os.path.exists(path) and os.path.getmtime(path) > built:
            return True

    return False


if the_archive_is_older_than_the_settings():
    build_the_library()

if not os.path.exists(ARCHIVE):
    raise SystemExit(f"[xtouch mbedtls] the archive is not there: {ARCHIVE}")

# The folder of the framework, so that the file of the configuration of this
# device can read the file of the configuration of the framework.
framework = framework_of_espressif()
if framework is None:
    raise SystemExit("[xtouch mbedtls] the framework of Espressif is not there")

env.Prepend(CPPPATH=[os.path.join(framework, "tools", "sdk", "esp32", "include", "mbedtls")])

# The archive that is built again comes first on the line of the link.
env.Prepend(LIBS=[env.File(ARCHIVE)])

print(f"[xtouch mbedtls] the secure side of the device is in front: {ARCHIVE}")
