#!/usr/bin/env python3
"""Test for the version of the firmware.

The device compares the version it has with the version the server offers,
and only installs the update when the one of the server is newer. So the
version of the build has to grow every time, and the name of the program and
the version inside the program have to be the same.

    python3 test/native/version_test.py
"""

import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
SCRIPT = os.path.join(ROOT, "scripts", "version.py")

checks = 0
failures = 0


def check(condition, what):
    global checks, failures
    checks += 1

    if not condition:
        failures += 1
        print(f"  FAIL  {what}")


def version_of(environment):
    """The version the script gives, with the given environment."""
    result = subprocess.run(
        [sys.executable, SCRIPT],
        capture_output=True,
        text=True,
        env={**os.environ, **environment})

    assert result.returncode == 0, result.stderr

    # The script prints the flag of the compiler:
    #   -D XTOUCH_FIRMWARE_VERSION=\"0.9.213\"
    return result.stdout.strip().split('"')[1].replace("\\", "")


def test_the_version_of_the_file():
    version = version_of({})

    check(version.count(".") == 2, f"the version of the file is a version: {version}")


def test_the_number_of_the_build_is_added():
    first = version_of({"XTOUCH_BUILD_NUMBER": "1"})
    second = version_of({"XTOUCH_BUILD_NUMBER": "2"})

    check(first != second, "two builds have two versions")

    parts = first.split(".")
    parts2 = second.split(".")

    check(int(parts2[2]) == int(parts[2]) + 1,
          "the number of the build is added to the version")


def test_the_version_can_be_told():
    version = version_of({"XTOUCH_VERSION": "4.5.6"})

    check(version == "4.5.6", "the version can be told")


def test_the_told_version_wins():
    version = version_of({"XTOUCH_VERSION": "4.5.6", "XTOUCH_BUILD_NUMBER": "9"})

    check(version == "4.5.6", "the version that is told wins")


def main():
    print("the version of the firmware")
    test_the_version_of_the_file()
    test_the_number_of_the_build_is_added()
    test_the_version_can_be_told()
    test_the_told_version_wins()

    print(f"{checks} checks, {failures} failures")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
