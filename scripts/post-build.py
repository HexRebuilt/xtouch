import json
import subprocess
import os
import hashlib
import sys

Import("env")

env = DefaultEnvironment()

# Release artifacts are written inside the repo (dist/) instead of a sibling
# folder so a plain `pio run` works on a fresh clone without external setup.
PROJECT_DIR = env.subst("$PROJECT_DIR")
DIST_DIR = os.path.join(PROJECT_DIR, "dist")
OTA_DIR = os.path.join(DIST_DIR, "ota")
WEBUSB_DIR = os.path.join(DIST_DIR, "webusb")
FW_DIR = os.path.join(DIST_DIR, "fw")


def ensure_dist_dirs():
    for d in (OTA_DIR, WEBUSB_DIR, FW_DIR):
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
        "url": f"http://xperiments.in/xtouch-bin/ota/xtouch.{version_value}.bin",
        "md5": md5,
    }

    # Serialize the webusb_manifest as a JSON string
    ota_serialized = json.dumps(ota, indent=2)

    # If you want to save it to a file, you can do:
    with open(os.path.join(OTA_DIR, "ota.json"), "w") as ota_file:
        ota_file.write(ota_serialized)


def post_build_manifest(version_value):

    webusb_manifest_fw_path = f"xtouch.web.{version_value}.bin"

    # Create a new JSON object with the updated version and path values
    webusb_manifest = {
        "name": "xtouch",
        "version": version_value,
        "builds": [
            {
                "chipFamily": "ESP32",
                "parts": [{"path": webusb_manifest_fw_path, "offset": 0}]
            }
        ]
    }

    # Serialize the webusb_manifest as a JSON string
    webusb_manifest_serialized = json.dumps(webusb_manifest, indent=2)

    # If you want to save it to a file, you can do:
    with open(os.path.join(WEBUSB_DIR, "webusb.manifest.json"), "w") as webusb_manifest_file:
        webusb_manifest_file.write(webusb_manifest_serialized)


def post_build_copy_ota_fw(version):
    ota_bin_source = os.path.join(PROJECT_DIR, ".pio/build/esp32dev/firmware.bin")
    ota_bin_target = os.path.join(OTA_DIR, f"xtouch.{version}.bin")
    subprocess.run(['cp', ota_bin_source, ota_bin_target])
    fw_bin_source = os.path.join(PROJECT_DIR, ".pio/build/esp32dev/firmware.bin")
    fw_bin_target = os.path.join(FW_DIR, "firmware.bin")
    subprocess.run(['cp', fw_bin_source, fw_bin_target])

def post_build_merge_bin(version):

    web_usb_fw = os.path.join(WEBUSB_DIR, f"xtouch.web.{version}.bin")
    # Resolve esptool from the PlatformIO toolchain instead of relying on a
    # `python`/`esptool.py` shim being present on PATH. PlatformIO runs this
    # script with its own interpreter (sys.executable), which has pyserial.
    esptool_py = os.path.join(
        env.PioPlatform().get_package_dir("tool-esptoolpy"), "esptool.py")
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

    subprocess.run(esptool_cmd, cwd=os.path.join(PROJECT_DIR, ".pio/build/esp32dev"))


def post_build_action(source, target, env):

    with open(os.path.join(PROJECT_DIR, "version.json"), "r") as version_file:
        version_data = json.load(version_file)
        version_value = version_data.get("version", "UNKNOWN")

    ensure_dist_dirs()
    delete_bin_files(OTA_DIR)
    delete_bin_files(WEBUSB_DIR)
    post_build_manifest(version_value)
    post_build_copy_ota_fw(version_value)
    post_build_create_ota_json(version_value)
    post_build_merge_bin(version_value)

    # Only bump the release version when explicitly requested (XTOUCH_BUMP_VERSION=1),
    # so ordinary local builds do not dirty version.json on every run.
    if os.environ.get("XTOUCH_BUMP_VERSION") == "1":
        post_build_increment_semver(os.path.join(PROJECT_DIR, "version.json"), bump_type="patch")
    print(f"XTOUCH POSTBUILD")


env.AddPostAction("buildprog", post_build_action)
