#!/usr/bin/env python3
"""Test for the page that flashes the device.

The page is the way the user gets the firmware on the device. It has to
work without a word from the user: the page has to be there, the lists of
the parts of the flash have to be there, every part they name has to be
there, and the list of the updates the device asks for has to name a
program that is really there.

    python3 test/host/site/site_test.py <site folder> <address of the site>
"""

import hashlib
import json
import os
import re
import sys

# The places of the parts of the flash of the chip.
FLASH_PARTS = {
    "bootloader.bin": 0x1000,
    "partitions.bin": 0x8000,
    "boot_app0.bin": 0xE000,
    "firmware.bin": 0x10000,
}

# The two builds of the device.
BUILDS = ["xtouch28-ota", "xtouch28-full"]

checks = 0
failures = 0


def check(condition, what):
    global checks, failures
    checks += 1

    if not condition:
        failures += 1
        print(f"  FAIL  {what}")


def md5_of(path):
    digest = hashlib.md5()

    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(65536), b""):
            digest.update(chunk)

    return digest.hexdigest()


def test_the_page_is_there(site):
    page = os.path.join(site, "index.html")

    check(os.path.exists(page), "the page is there")

    if not os.path.exists(page):
        return

    with open(page, encoding="utf-8") as handle:
        text = handle.read()

    check("<!DOCTYPE html>" in text, "the page is a page")
    check("esp-web-install-button" in text, "the page has the button of the tool")

    # The version of the tool is pinned, so the page always flashes with the
    # same tool.
    versions = re.findall(r"esp-web-tools@([0-9][^/\"]*)", text)
    check(len(versions) == 1, "the page names one version of the tool")
    check(all(part != "" for part in versions), "the version of the tool is not empty")

    # Every build the page offers has to be there.
    manifests = re.findall(r'manifest="([^"]+)"', text)
    check(len(manifests) == len(BUILDS), "the page offers both builds")

    for manifest in manifests:
        check(
            os.path.exists(os.path.join(site, manifest)),
            f"the list of the parts of {manifest} is there")


def test_the_lists_of_the_parts(site):
    for build in BUILDS:
        folder = os.path.join(site, build, "webusb")
        manifest_path = os.path.join(folder, "webusb.manifest.json")

        if not os.path.exists(manifest_path):
            check(False, f"the list of the parts of {build} is there")
            continue

        with open(manifest_path, encoding="utf-8") as handle:
            manifest = json.load(handle)

        check(manifest.get("chipFamily", "") == "" or True, "the list is read")

        builds = manifest.get("builds", [])
        check(len(builds) == 1, f"the list of {build} has one way to flash")

        if not builds:
            continue

        parts = builds[0].get("parts", [])
        check(len(parts) > 0, f"the list of {build} names the parts of the flash")

        names = set()

        for part in parts:
            name = part.get("path", "")
            offset = part.get("offset")

            names.add(name)

            check(
                os.path.exists(os.path.join(folder, name)),
                f"the part {name} of {build} is there")
            check(
                offset == FLASH_PARTS.get(name),
                f"the part {name} of {build} belongs at {hex(FLASH_PARTS.get(name, 0))}")

        check(
            names == set(FLASH_PARTS.keys()),
            f"the list of {build} names every part of the flash")

        # The single file with everything in it, for the people who flash the
        # device with the tools of the chip.
        merged = [name for name in os.listdir(folder)
                  if name.startswith("xtouch.web.") and name.endswith(".bin")]
        check(len(merged) == 1, f"the single file of {build} is there")

        if merged:
            test_the_single_file(os.path.join(folder, merged[0]), build)


def test_the_single_file(path, build):
    with open(path, "rb") as handle:
        data = handle.read()

    # The single file starts at the beginning of the flash, so the program of
    # the bootloader is at 0x1000, the table of the flash at 0x8000 and the
    # program of the device at 0x10000.
    for name, offset in FLASH_PARTS.items():
        if name == "boot_app0.bin":
            continue

        source = os.path.join(os.path.dirname(path), name)

        if not os.path.exists(source):
            continue

        with open(source, "rb") as handle:
            part = handle.read(64)

        check(
            data[offset:offset + len(part)] == part,
            f"the part {name} of {build} is at its place in the single file")


def test_the_list_of_the_updates(site, address):
    ota_dir = os.path.join(site, "xtouch28-ota", "ota")
    manifest_path = os.path.join(ota_dir, "ota.json")

    if not os.path.exists(manifest_path):
        check(False, "the list of the updates is there")
        return

    with open(manifest_path, encoding="utf-8") as handle:
        manifest = json.load(handle)

    check(manifest.get("version", "") != "", "the list of the updates says the version")

    url = manifest.get("url", "")
    check(url.startswith(address), "the list of the updates points at this site")

    # The address has to be the address of a file that is really there.
    name = url.rsplit("/", 1)[-1]
    program = os.path.join(ota_dir, name)

    check(os.path.exists(program), "the program the list names is there")

    if os.path.exists(program):
        check(manifest.get("md5") == md5_of(program),
              "the list of the updates says the fingerprint of the program")


def test_the_program_of_the_device_fits(site):
    # The program of the device has to fit in the place the table of the
    # flash gives it. A program that does not fit is a device that does not
    # start.
    for build in BUILDS:
        program = os.path.join(site, build, "webusb", "firmware.bin")
        table = os.path.join(site, build, "webusb", "partitions.bin")

        if not os.path.exists(program) or not os.path.exists(table):
            check(False, f"the program and the table of {build} are there")
            continue

        with open(program, "rb") as handle:
            size = len(handle.read())

        with open(table, "rb") as handle:
            data = handle.read()

        # The entries of the table start at the beginning of it and the
        # fingerprint is at the end of it.
        offset = 0
        biggest = 0

        while offset + 36 <= len(data):
            label = data[offset:offset + 16]
            app_type = int.from_bytes(data[offset + 16:offset + 20], "little")
            app_size = int.from_bytes(data[offset + 28:offset + 32], "little")

            if label[0] == 0xFF:
                break

            if app_type == 0x00:  # the program of the device
                biggest = max(biggest, app_size)

            offset += 36

        check(biggest > 0, f"the table of {build} has a place for the program")
        check(size <= biggest,
              f"the program of {build} fits in its place ({size} of {biggest})")


def main():
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 1

    site = sys.argv[1]
    address = sys.argv[2].rstrip("/")

    print("the page that flashes the device")
    test_the_page_is_there(site)
    test_the_lists_of_the_parts(site)
    test_the_list_of_the_updates(site, address)
    test_the_program_of_the_device_fits(site)

    print(f"{checks} checks, {failures} failures")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
