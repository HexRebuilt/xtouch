#ifndef _XLCD_EEPROM
#define _XLCD_EEPROM

// Small persistent scalars (e.g. TFT flip) live in NVS rather than a file:
// they survive a filesystem reformat and cost no data-partition space.

#include <Arduino.h>
#include <Preferences.h>
#include "debug.h"

#define XTOUCH_EEPROM_SIZE 12

#define XTOUCH_EEPROM_POS_TFTFLIP 0

#define XTOUCH_EEPROM_NAMESPACE "xtouch"

void xtouch_eeprom_setup()
{
    // The namespace is opened for writing, so it is there when the values are
    // read. Nothing is cleared: the values of the namespace are the ones the
    // user chose, and they have to survive a restart of the device.
    Preferences preferences;
    if (!preferences.begin(XTOUCH_EEPROM_NAMESPACE, false))
    {
        ConsoleError.println("[XTouch][EEPROM] NVS namespace unavailable");
    }
    else
    {
        preferences.end();
    }
}

void xtouch_eeprom_write(int address, byte value)
{
    if (address < 0 || address >= XTOUCH_EEPROM_SIZE)
    {
        return;
    }

    Preferences preferences;
    if (!preferences.begin(XTOUCH_EEPROM_NAMESPACE, false))
    {
        ConsoleError.println("[XTouch][EEPROM] NVS write failed");
        return;
    }

    char key[8];
    snprintf(key, sizeof(key), "v%d", address);
    preferences.putUChar(key, value);
    preferences.end();
}

uint8_t xtouch_eeprom_read(int address)
{
    if (address < 0 || address >= XTOUCH_EEPROM_SIZE)
    {
        return 0;
    }

    Preferences preferences;
    if (!preferences.begin(XTOUCH_EEPROM_NAMESPACE, true))
    {
        ConsoleError.println("[XTouch][EEPROM] NVS read failed");
        return 0;
    }

    char key[8];
    snprintf(key, sizeof(key), "v%d", address);
    uint8_t result = preferences.getUChar(key, 0);
    preferences.end();

    return result;
}

#endif
