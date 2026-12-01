#!/usr/bin/env python3
"""Test for the list of the updates of the device.

The device asks one place for the list of the updates it can install. The
list has to say which version is there and where the program itself is, and
the place it names has to be the place the program really is.

    python3 test/native/ota_manifest_test.py
"""

import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SCRIPT = os.path.join(ROOT, "scripts", "write-ota-manifest.py")

# The address of the page that flashes the device.
SITE = "https://example.org/xtouch"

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


def make_site(folder, program="xtouch.1.2.3.bin", content=b"the program"):
    ota = os.path.join(folder, "xtouch28-ota", "ota")
    os.makedirs(ota)

    if program is not None:
        with open(os.path.join(ota, program), "wb") as handle:
            handle.write(content)

    return ota


def run(folder, base=SITE):
    return subprocess.run(
        [sys.executable, SCRIPT, folder, base],
        capture_output=True, text=True)


def test_the_list_is_written():
    folder = tempfile.mkdtemp()

    try:
        ota = make_site(folder, content=b"the program of the device")

        answer = run(folder)

        check(answer.returncode == 0, "the list is written")
        check(os.path.exists(os.path.join(ota, "ota.json")), "the list is there")

        with open(os.path.join(ota, "ota.json"), encoding="utf-8") as handle:
            manifest = json.load(handle)

        check(manifest.get("version") == "1.2.3", "the list says the version")
        check(
            manifest.get("url") == f"{SITE}/xtouch28-ota/ota/xtouch.1.2.3.bin",
            "the list says where the program is")
        check(
            manifest.get("md5") == md5_of(os.path.join(ota, "xtouch.1.2.3.bin")),
            "the list says the fingerprint of the program")
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def test_the_newest_program_wins():
    folder = tempfile.mkdtemp()

    try:
        ota = make_site(folder, program="xtouch.1.2.3.bin", content=b"old")
        with open(os.path.join(ota, "xtouch.1.10.0.bin"), "wb") as handle:
            handle.write(b"new")

        run(folder)

        with open(os.path.join(ota, "ota.json"), encoding="utf-8") as handle:
            manifest = json.load(handle)

        # 1.10.0 is newer than 1.2.3, even though the name sorts before it.
        check(manifest.get("version") == "1.10.0", "the newest program is the one that is offered")
        check(
            manifest.get("url", "").endswith("xtouch.1.10.0.bin"),
            "the list names the newest program")
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def test_a_file_that_is_not_a_program_is_ignored():
    folder = tempfile.mkdtemp()

    try:
        ota = make_site(folder, program="xtouch.1.2.3.bin")
        with open(os.path.join(ota, "notes.txt"), "w", encoding="utf-8") as handle:
            handle.write("not a program")

        run(folder)

        with open(os.path.join(ota, "ota.json"), encoding="utf-8") as handle:
            manifest = json.load(handle)

        check(manifest.get("version") == "1.2.3", "a file that is not a program is left alone")
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def test_a_missing_build_is_refused():
    folder = tempfile.mkdtemp()

    try:
        answer = run(folder)
        check(answer.returncode != 0, "a site without a build is refused")
        check(answer.stderr.strip() != "", "the refusal says why")
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def test_a_build_without_a_program_is_refused():
    folder = tempfile.mkdtemp()

    try:
        make_site(folder, program=None)

        answer = run(folder)
        check(answer.returncode != 0, "a build without a program is refused")
    finally:
        shutil.rmtree(folder, ignore_errors=True)


def main():
    print("the list of the updates")
    test_the_list_is_written()
    test_the_newest_program_wins()
    test_a_file_that_is_not_a_program_is_ignored()
    test_a_missing_build_is_refused()
    test_a_build_without_a_program_is_refused()

    print(f"{checks} checks, {failures} failures")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
