import json
import subprocess
import os
import hashlib
import sys

Import("env")

env = DefaultEnvironment()

# Release artifacts are written inside the repo (dist/) instead of a sibling
# folder so a plain `pio run` works on a fresh clone without external setup.
#
# Every build has its own folder, because the two builds of the device are
# not the same program: one of them can update itself over the air and the
# other one has more room.
PROJECT_DIR = env.subst("$PROJECT_DIR")
BUILD_DIR = env.subst("$BUILD_DIR")
ENV_NAME = env.subst("$PIOENV")
DIST_DIR = os.path.join(PROJECT_DIR, "dist", ENV_NAME)
OTA_DIR = os.path.join(DIST_DIR, "ota")
WEBUSB_DIR = os.path.join(DIST_DIR, "webusb")
FW_DIR = os.path.join(DIST_DIR, "fw")

# The version of this build. The script that knows it is the one the
# compiler is told about, so the name of the program and the version inside
# the program can never disagree.
sys.path.insert(0, os.path.join(PROJECT_DIR, "scripts"))

from version import firmware_version

# Whether this build can update itself over the air. Only the build with two
# places for the program can: the other one has no place to put the new
# program in. The answer comes from the build itself, so the two can never
# disagree.
OTA_SUPPORTED = "XTOUCH_OTA_SUPPORTED=0" not in env.subst("$BUILD_FLAGS")

# Where the device looks for the update of itself.
#
# The address can be given by the environment, so the same build can be
# published in more than one place. The default is the place the original
# project publishes on.
OTA_BASE_URL = os.environ.get(
    "XTOUCH_OTA_BASE_URL", "http://xperiments.in/xtouch-bin/ota").rstrip("/")


def ensure_dist_dirs():
    folders = [WEBUSB_DIR, FW_DIR]

    if OTA_SUPPORTED:
        folders.append(OTA_DIR)

    for d in folders:
        os.makedirs(d, exist_ok=True)


def calculate_md5_and_size(file_path):
    # Create an MD5 hash object
    md5_hash = hashlib.md5()

    try:
        # Open the file in binary read mode
        with open(file_path, "rb") as file:
            # Read the file in chunks
            chunk_size = 4096  # You can adjust the chunk size as needed
            file_size = 0

            while True:
                chunk = file.read(chunk_size)
                if not chunk:
                    break
                md5_hash.update(chunk)
                file_size += len(chunk)

        # Get the hexadecimal representation of the MD5 hash
        md5_hex = md5_hash.hexdigest()

        return md5_hex, file_size

    except FileNotFoundError:
        print(f"File not found: {file_path}")
        return None, None


def delete_bin_files(directory):
    try:
        for filename in os.listdir(directory):
            if filename.endswith(".bin"):
                file_path = os.path.join(directory, filename)
                os.remove(file_path)
                print(f"Deleted: {file_path}")
        print("All .bin files deleted successfully.")
    except Exception as e:
        print(f"An error occurred: {str(e)}")


def post_build_increment_semver(json_file, bump_type="patch"):
    # Load the JSON from the file
    with open(json_file, 'r') as f:
        data = json.load(f)

    # Get the current version from the JSON
    version = data.get("version", "0.0.1").split(".")

    # Increment the version based on the bump type (major, minor, or patch)
    if bump_type == "major":
        version[0] = str(int(version[0]) + 1)
        version[1] = "0"
        version[2] = "0"
    elif bump_type == "minor":
        version[1] = str(int(version[1]) + 1)
        version[2] = "0"
    elif bump_type == "patch":
        version[2] = str(int(version[2]) + 1)
    else:
        raise ValueError("Bump type must be 'major', 'minor', or 'patch'.")

    # Update the version in the JSON
    data["version"] = ".".join(version)

    # Save the updated JSON to the file
    with open(json_file, 'w') as f:
        json.dump(data, f, indent=2)


def post_build_create_ota_json(version_value):

    md5, size = calculate_md5_and_size(
        os.path.join(OTA_DIR, f"xtouch.{version_value}.bin"))
    ota = {
        "version": version_value,
        "url": f"{OTA_BASE_URL}/xtouch.{version_value}.bin",
        "md5": md5,
    }

    # Serialize the webusb_manifest as a JSON string
    ota_serialized = json.dumps(ota, indent=2)

    # If you want to save it to a file, you can do:
    with open(os.path.join(OTA_DIR, "ota.json"), "w") as ota_file:
        ota_file.write(ota_serialized)


# The parts of the flash of the chip, and where each of them belongs.
#
# The browser writes every part at its own place, so the table of the flash
# of the device and the place of the program both end up on the device. The
# empty part of the update table is needed by the builds that can update
# themselves over the air.
FLASH_PARTS = [
    ("bootloader.bin", 0x1000),
    ("partitions.bin", 0x8000),
    ("boot_app0.bin", 0xE000),
    ("firmware.bin", 0x10000),
]


def find_boot_app0():
    # The empty update table comes with the framework of the chip, not with
    # the project, so it is looked up in the framework.
    framework = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
    candidate = os.path.join(framework, "tools", "partitions", "boot_app0.bin")

    if os.path.exists(candidate):
        return candidate

    return None


def post_build_manifest(version_value):

    # The name is what the browser shows while it flashes, so it says which
    # of the two builds of the device this is.
    names = {
        "xtouch28-ota": "xTouch 2.8 (standard)",
        "xtouch28-full": "xTouch 2.8 (full)",
    }

    parts = []

    for name, offset in FLASH_PARTS:
        if name == "boot_app0.bin":
            source = find_boot_app0()

            if source is None:
                # Without the empty update table the device still starts,
                # but it cannot be told to start the other program.
                continue
        else:
            source = os.path.join(BUILD_DIR, name)

        target = os.path.join(WEBUSB_DIR, name)
        subprocess.run(['cp', source, target])

        parts.append({"path": name, "offset": offset})

    # Create a new JSON object with the updated version and path values
    webusb_manifest = {
        "name": names.get(ENV_NAME, "xTouch 2.8"),
        "version": version_value,
        "builds": [
            {
                "chipFamily": "ESP32",
                "parts": parts
            }
        ]
    }

    # Serialize the webusb_manifest as a JSON string
    webusb_manifest_serialized = json.dumps(webusb_manifest, indent=2)

    # If you want to save it to a file, you can do:
    with open(os.path.join(WEBUSB_DIR, "webusb.manifest.json"), "w") as webusb_manifest_file:
        webusb_manifest_file.write(webusb_manifest_serialized)


def post_build_copy_ota_fw(version):
    if OTA_SUPPORTED:
        ota_bin_source = os.path.join(BUILD_DIR, "firmware.bin")
        ota_bin_target = os.path.join(OTA_DIR, f"xtouch.{version}.bin")
        subprocess.run(['cp', ota_bin_source, ota_bin_target])

    fw_bin_source = os.path.join(BUILD_DIR, "firmware.bin")
    fw_bin_target = os.path.join(FW_DIR, "firmware.bin")
    subprocess.run(['cp', fw_bin_source, fw_bin_target])


def post_build_merge_bin(version):

    web_usb_fw = os.path.join(WEBUSB_DIR, f"xtouch.web.{version}.bin")
    # Resolve esptool from the PlatformIO toolchain instead of relying on a
    # `python`/`esptool.py` shim being present on PATH. PlatformIO runs this
    # script with its own interpreter (sys.executable), which has pyserial.
    esptool_py = os.path.join(
        env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")

    # The single file with everything in it, for the people who flash the
    # device with the tools of the chip instead of with the browser.
    esptool_cmd = [
        sys.executable, esptool_py,
        '--chip', 'ESP32',
        'merge_bin',
        '-o', web_usb_fw,
        '--flash_mode', 'dio',
        '--flash_size', '4MB',
        '0x1000', 'bootloader.bin',
        '0x8000', 'partitions.bin',
        '0x10000', 'firmware.bin'
    ]

    subprocess.run(esptool_cmd, cwd=BUILD_DIR)


def post_build_action(source, target, env):

    version_value = firmware_version()

    ensure_dist_dirs()

    if OTA_SUPPORTED:
        delete_bin_files(OTA_DIR)

    delete_bin_files(WEBUSB_DIR)
    post_build_manifest(version_value)
    post_build_copy_ota_fw(version_value)

    if OTA_SUPPORTED:
        post_build_create_ota_json(version_value)

    post_build_merge_bin(version_value)

    # Only bump the release version when explicitly requested (XTOUCH_BUMP_VERSION=1),
    # so ordinary local builds do not dirty version.json on every run.
    if os.environ.get("XTOUCH_BUMP_VERSION") == "1":
        post_build_increment_semver(os.path.join(PROJECT_DIR, "version.json"), bump_type="patch")
    print(f"XTOUCH POSTBUILD {ENV_NAME}")


env.AddPostAction("buildprog", post_build_action)
