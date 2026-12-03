import os

# The place where the device looks for the update of itself.
#
# The address of the page that flashes the device is given by the
# environment, so the device and the page are served from the same place.
# Without one the device uses the place this repository publishes on.
#
#   XTOUCH_OTA_BASE_URL=https://example.org/xtouch28-ota/ota
#
# The device wants the file with the list of the updates, not the folder.

base = os.environ.get("XTOUCH_OTA_BASE_URL", "").rstrip("/")

if base:
    url = f"{base}/ota.json"
else:
    url = "https://hexrebuilt.github.io/xtouch/xtouch28-ota/ota/ota.json"

print(f"-D XTOUCH_OTA_URL=\\\"{url}\\\"")
