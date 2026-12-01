#!/usr/bin/env python3
"""Writes the list of the updates the device looks for.

The device asks one place for the list of the updates it can install. The
list says which version is there and where the program itself is. The
address of the list is the address of the page that flashes the device, so
the device and the page are always served from the same place.

    python3 scripts/write-ota-manifest.py <site folder> <address of the site>

The address of the site is the root of the page, for example
https://example.org/xtouch. The list is written in the folder of the build
that can update itself over the air.
"""

import hashlib
import json
import os
import sys

# The build with two places for the program is the only one a device can
# update itself to.
OTA_BUILD = "xtouch28-ota"


def md5_of(path):
    digest = hashlib.md5()

    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)

    return digest.hexdigest()


def version_of(name):
    """The version of a program of the device, or None when the name is not
    the name of a program."""
    if not name.startswith("xtouch.") or not name.endswith(".bin"):
        return None

    middle = name[len("xtouch."):-len(".bin")]

    parts = middle.split(".")

    if len(parts) != 3:
        return None

    try:
        return tuple(int(part) for part in parts)
    except ValueError:
        return None


def newest_program(folder):
    """The program with the highest version in the folder."""
    best = None
    bestVersion = None

    for name in os.listdir(folder):
        version = version_of(name)

        if version is None:
            continue

        if bestVersion is None or version > bestVersion:
            best = name
            bestVersion = version

    return best


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 1

    site = sys.argv[1]
    base = sys.argv[2].rstrip("/")

    ota_dir = os.path.join(site, OTA_BUILD, "ota")

    if not os.path.isdir(ota_dir):
        print(f"There is no build for the updates in {ota_dir}", file=sys.stderr)
        return 1

    program = newest_program(ota_dir)

    if program is None:
        print(f"There is no program to update to in {ota_dir}", file=sys.stderr)
        return 1

    version = version_of(program)

    manifest = {
        "version": ".".join(str(part) for part in version),
        "url": f"{base}/{OTA_BUILD}/ota/{program}",
        "md5": md5_of(os.path.join(ota_dir, program)),
    }

    target = os.path.join(ota_dir, "ota.json")

    with open(target, "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=2)

    print(f"{target}: version {manifest['version']}")

    return 0


if __name__ == "__main__":
    sys.exit(main())
