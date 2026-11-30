// Bridges the C material library to the remote catalogue sources.
//
// The UI (C) talks to this file through the two functions declared in
// materials.h, so no ArduinoJson leaks into the C side of the project.

#include <Arduino.h>
#include "debug.h"
#include "materials.hpp"
#include "types.h"
#include "filesystem.h"
#include "paths.h"

extern "C" int xtouch_materials_refresh_remote(void)
{
    if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
    {
        ConsoleInfo.println(F("[XTouch][Materials] No remote source configured"));
        return -1;
    }

    return xtouch_materials_refresh_bambuddy(xTouchConfig.xTouchBambuddyUrl, xTouchConfig.xTouchBambuddyApiKey);
}

extern "C" void xtouch_materials_set_source(const char *url, const char *key)
{
    if (url == NULL)
    {
        xTouchConfig.xTouchBambuddyUrl[0] = '\0';
    }
    else
    {
        strncpy(xTouchConfig.xTouchBambuddyUrl, url, sizeof(xTouchConfig.xTouchBambuddyUrl) - 1);
        xTouchConfig.xTouchBambuddyUrl[sizeof(xTouchConfig.xTouchBambuddyUrl) - 1] = '\0';
    }

    if (key == NULL)
    {
        xTouchConfig.xTouchBambuddyApiKey[0] = '\0';
    }
    else
    {
        strncpy(xTouchConfig.xTouchBambuddyApiKey, key, sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1);
        xTouchConfig.xTouchBambuddyApiKey[sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1] = '\0';
    }

    // The settings file holds more than the source address, so it is read,
    // updated and written back.
    DynamicJsonDocument settings = xtouch_filesystem_readJson(LittleFS, xtouch_paths_settings, false, 1024);
    settings["bambuddyUrl"] = xTouchConfig.xTouchBambuddyUrl;
    settings["bambuddyKey"] = xTouchConfig.xTouchBambuddyApiKey;
    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_settings, settings);
}
