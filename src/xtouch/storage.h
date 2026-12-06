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
#include "filesystem.h"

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

    // The files that the device expects but that were never written are made
    // here, empty. The core of the chip complains in its log when it is asked
    // for a file that is not there, and a file that is empty is not a mistake.
    xtouch_filesystem_make_file(LittleFS, xtouch_paths_materials, "{\"materials\":[]}");
    xtouch_filesystem_make_file(LittleFS, xtouch_paths_printers, "{\"printers\":[]}");
    xtouch_filesystem_make_file(LittleFS, xtouch_paths_pair, "{}");

    ConsoleInfo.printf("[XTouch][FS] LittleFS mounted, %u/%u bytes used\n",
                       (unsigned int)LittleFS.usedBytes(),
                       (unsigned int)LittleFS.totalBytes());
    return true;
}

#endif
