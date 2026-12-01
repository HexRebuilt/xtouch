#ifndef _XLCD_FIRMWARE
#define _XLCD_FIRMWARE

#include <Arduino.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <stdio.h>

struct SemVer
{
    int major;
    int minor;
    int patch;
};

bool parseSemVer(const char *version, SemVer &semver)
{
    int parsed = sscanf(version, "%d.%d.%d", &semver.major, &semver.minor, &semver.patch);
    return parsed == 3;
}

int compareSemVer(const SemVer &v1, const SemVer &v2)
{
    if (v1.major != v2.major)
    {
        return v1.major - v2.major;
    }
    if (v1.minor != v2.minor)
    {
        return v1.minor - v2.minor;
    }
    if (v1.patch != v2.patch)
    {
        return v1.patch - v2.patch;
    }
    return 0; // Both versions are equal
}

bool isSemVerGreaterThan(const SemVer &v1, const SemVer &v2)
{
    return compareSemVer(v1, v2) > 0;
}

bool isSemVerLessThan(const SemVer &v1, const SemVer &v2)
{
    return compareSemVer(v1, v2) < 0;
}

bool isSemVerEqualTo(const SemVer &v1, const SemVer &v2)
{
    return compareSemVer(v1, v2) == 0;
}

#define XTOUCH_FIRMWARE_DOWNLOAD_RETRIES 5
byte xtouch_firmware_updateDownloadRetries = 0;

// Whether this build can update itself over the air. Only the build with
// two places for the program can: the other one has no place to put the
// new program in.
#ifndef XTOUCH_OTA_SUPPORTED
#define XTOUCH_OTA_SUPPORTED 1
#endif

bool xtouch_firmware_semverNeedsUpdate(const char *compare)
{
    SemVer version1, version2;

    if (parseSemVer(XTOUCH_FIRMWARE_VERSION, version1) && parseSemVer(compare, version2))
    {
        if (isSemVerGreaterThan(version2, version1))
        {
            return true;
        }
        return false;
    }

    return false;
}

void xtouch_firmware_onProgress(int progress)
{
    lv_label_set_text_fmt(introScreenCaption, LV_SYMBOL_CHARGE " Updating %d%%", progress);
    lv_timer_handler();
    lv_task_handler();
}

// Downloads and flashes an OTA update directly into the inactive app partition,
// then reboots. The image is never staged on the data partition.
void xtouch_firmware_checkOnlineFirmwareUpdate(void)
{
#if !XTOUCH_OTA_SUPPORTED
    // This build has only one place for the program, so there is nowhere
    // to put a new one. The switch in the settings is not there either.
    return;
#else
    if (!xTouchConfig.xTouchOTAEnabled)
    {
        return;
    }

    lv_label_set_text(introScreenCaption, LV_SYMBOL_CHARGE " Checking for OTA Update");
    lv_timer_handler();
    lv_task_handler();

    String otaJson;

    // The place where the device looks for its updates. It is the place the
    // configuration says, or the place the device knows when the
    // configuration says nothing.
    const char *otaUrl = xTouchConfig.xTouchOtaUrl[0] != '\0'
                             ? xTouchConfig.xTouchOtaUrl
                             : xtouch_paths_firmware_ota_file;

    if (!xtouch_net_get_string(otaUrl, otaJson))
    {
        lv_label_set_text(introScreenCaption, LV_SYMBOL_WARNING " Failed to download update");
        lv_timer_handler();
        lv_task_handler();
        delay(3000);
        return;
    }

    DynamicJsonDocument doc(1024);
    if (deserializeJson(doc, otaJson) != DeserializationError::Ok)
    {
        lv_label_set_text(introScreenCaption, LV_SYMBOL_WARNING " Invalid OTA manifest");
        lv_timer_handler();
        lv_task_handler();
        delay(3000);
        return;
    }

    const char *version = doc["version"] | "";
    if (version[0] == '\0' || !xtouch_firmware_semverNeedsUpdate(version))
    {
        return;
    }

    lv_label_set_text_fmt(introScreenCaption, LV_SYMBOL_CHARGE " Downloading Update %d%%", 0);
    lv_timer_handler();
    lv_task_handler();

    const char *url = doc["url"] | "";
    const char *md5 = doc["md5"] | "";
    int result = xtouch_net_install_firmware(url, md5, xtouch_firmware_onProgress);

    if (result == 0)
    {
        lv_label_set_text(introScreenCaption, LV_SYMBOL_OK " Update installed, rebooting");
        lv_timer_handler();
        lv_task_handler();
        delay(2000);
        ESP.restart();
        return;
    }

    lv_label_set_text_fmt(introScreenCaption, LV_SYMBOL_WARNING " Failed to install update. Retry (%d/%d)",
                          xtouch_firmware_updateDownloadRetries + 1, XTOUCH_FIRMWARE_DOWNLOAD_RETRIES);
    lv_timer_handler();
    lv_task_handler();
    delay(3000);

    xtouch_firmware_updateDownloadRetries++;
    if (xtouch_firmware_updateDownloadRetries >= XTOUCH_FIRMWARE_DOWNLOAD_RETRIES)
    {
        // Repeated failures: disable OTA so the device can always boot.
        xTouchConfig.xTouchOTAEnabled = false;
        xtouch_settings_save();
        lv_label_set_text(introScreenCaption, LV_SYMBOL_WARNING " OTA disabled after repeated failures");
        lv_timer_handler();
        lv_task_handler();
        delay(3000);
        return;
    }

    xtouch_firmware_checkOnlineFirmwareUpdate();
#endif
}

#endif
