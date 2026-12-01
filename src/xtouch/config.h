#ifndef _XLCD_JSONCONFIG
#define _XLCD_JSONCONFIG

#include <ArduinoJson.h>
#include "filesystem.h"
#include "paths.h"

/*
{
  "ssid": "xperiments-2.4G",
  "pwd": "viernes13",
  "timeout": "15000",
  "coldboot": "5000",
  "mqtt": {
    "host": "192.168.0.18",
    "accessCode": "24660910",
    "serialNumber": "01S00C342600288",
    "printerModel": "P1P"
  }
}
*/

// Copies a value of the configuration into a field of the device, without
// letting it overflow and without reading from a field that is not there.
inline void xtouch_config_copy(char *destination, size_t size, const char *value)
{
    if (destination == NULL || size == 0)
    {
        return;
    }

    if (value == NULL)
    {
        destination[0] = '\0';
        return;
    }

    strncpy(destination, value, size - 1);
    destination[size - 1] = '\0';
}

DynamicJsonDocument xtouch_load_config()
{
    DynamicJsonDocument config = xtouch_filesystem_readJson(LittleFS, xtouch_paths_config);

    // A configuration that is not there, or that is only half there, must not
    // take the device down: every field that is missing simply stays empty.
    xtouch_config_copy(xTouchConfig.xTouchAccessCode, sizeof(xTouchConfig.xTouchAccessCode),
                        config["mqtt"]["accessCode"].as<const char *>());
    xtouch_config_copy(xTouchConfig.xTouchSerialNumber, sizeof(xTouchConfig.xTouchSerialNumber),
                        config["mqtt"]["serialNumber"].as<const char *>());
    xtouch_config_copy(xTouchConfig.xTouchHost, sizeof(xTouchConfig.xTouchHost),
                        config["mqtt"]["host"].as<const char *>());
    xtouch_config_copy(xTouchConfig.xTouchPrinterModel, sizeof(xTouchConfig.xTouchPrinterModel),
                        config["mqtt"]["printerModel"].as<const char *>());
    xtouch_config_copy(xTouchConfig.xTouchPrinterName, sizeof(xTouchConfig.xTouchPrinterName),
                        config["mqtt"]["printerName"].as<const char *>());

    return config;
}

#endif
