// Bridges the C material library to the remote catalogue sources.
//
// The UI (C) talks to this file through the two functions declared in
// materials.h, so no ArduinoJson leaks into the C side of the project.

#include <Arduino.h>
#include "debug.h"
#include "materials.hpp"
#include "printer_id.h"
#include "types.h"
#include "filesystem.h"
#include "paths.h"
#include "secrets.h"

extern "C" int xtouch_materials_refresh_remote(void)
{
    if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
    {
        ConsoleInfo.println(F("[XTouch][Materials] No remote source configured"));
        return -1;
    }

    return xtouch_materials_refresh_bambuddy(xTouchConfig.xTouchBambuddyUrl, xTouchConfig.xTouchBambuddyApiKey);
}

extern "C" int xtouch_materials_fetch_spools(const char *url, const char *key)
{
    // A fetch does not change the settings of the device.
    //
    // The address and the key are the ones of the question, and the library
    // of the materials is filled with the spools that came. The settings of
    // the device are written by the save of the page of the setup, and by
    // nothing else.
    //
    // This used to be the other way around: the fetch wrote the address and
    // the key into the file of the settings, so a button that asks for a list
    // of spools could replace a source that worked with one that does not.
    // The address of the source of the status is the same address, and the
    // status of the printer stopped coming with it.
    return xtouch_materials_refresh_bambuddy(url, key);
}
