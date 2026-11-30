#ifndef _XLCD_STORAGE
#define _XLCD_STORAGE

// Storage backend for the 2.8 build. The device no longer requires (or uses)
// an SD card: all configuration, settings, touch calibration and cache live in
// LittleFS on the internal flash partition. Small scalars can additionally use
// NVS via <Preferences> where appropriate.

#include <Arduino.h>
#include <LittleFS.h>
#include "debug.h"
#include "paths.h"

// Mount LittleFS, formatting the partition on first boot or after corruption.
// Returns true when the filesystem is mounted and the working directory exists.
bool xtouch_storage_setup()
{
    if (!LittleFS.begin(true))
    {
        ConsoleError.println("[XTouch][FS] LittleFS mount failed");
        return false;
    }

    if (!LittleFS.exists(xtouch_paths_root))
    {
        LittleFS.mkdir(xtouch_paths_root);
    }

    ConsoleInfo.printf("[XTouch][FS] LittleFS mounted, %u/%u bytes used\n",
                       (unsigned int)LittleFS.usedBytes(),
                       (unsigned int)LittleFS.totalBytes());
    return true;
}

#endif
