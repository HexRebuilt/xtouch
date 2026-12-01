#!/usr/bin/env python3
"""The version of the firmware.

The version of the program is in version.json. The build on the server gives
every build a version of its own, so the device knows that there is
something new to install: the number of the build is added to the version of
the file.

    XTOUCH_BUILD_NUMBER=7    ->  0.9.220 for a file that says 0.9.213
    XTOUCH_VERSION=1.2.3     ->  1.2.3, whatever the file says

The build asks this script for the version in two ways: as a flag of the
compiler, and as a function the scripts of the build call.
"""

import json
import os

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, ".."))


def firmware_version():
    """The version of this build."""
    with open(os.path.join(ROOT, "version.json"), encoding="utf-8") as handle:
        version = json.load(handle).get("version", "0.0.0")

    number = os.environ.get("XTOUCH_BUILD_NUMBER")

    if number:
        try:
            major, minor, patch = version.split(".")
            version = f"{major}.{minor}.{int(patch) + int(number)}"
        except ValueError:
            # A version that is not three numbers is left alone.
            pass

    override = os.environ.get("XTOUCH_VERSION")

    if override:
        version = override

    return version


if __name__ == "__main__":
    print(f"-D XTOUCH_FIRMWARE_VERSION=\\\"{firmware_version()}\\\"")
