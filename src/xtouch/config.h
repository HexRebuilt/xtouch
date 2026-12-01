#ifndef _XLCD_JSONCONFIG
#define _XLCD_JSONCONFIG

#include <ArduinoJson.h>
#include "filesystem.h"
#include "paths.h"
#include "provision_form.hpp"

/*
{
  "ssid": "xperiments-2.4G",
  "pwd": "viernes13",
  "timeout": "15000",
  "coldboot": "5000",
  "otaUrl": "https://example.org/xtouch/ota.json",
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

// Reads the configuration of the device.
//
// The configuration is written by the portal of the device or by a file on
// the disk of the device. A configuration that is not there, or that is only
// half there, must not take the device down: every field that is missing
// simply stays empty, and the device opens its own network.
DynamicJsonDocument xtouch_load_config()
{
    DynamicJsonDocument config = xtouch_filesystem_readJson(LittleFS, xtouch_paths_config);

    char ssid[64];
    char password[64];
    char otaUrl[128];

    // The fields are emptied first, so a configuration that is only half
    // there cannot leave the old value of a field behind.
    ssid[0] = '\0';
    password[0] = '\0';
    otaUrl[0] = '\0';
    xTouchConfig.xTouchHost[0] = '\0';
    xTouchConfig.xTouchAccessCode[0] = '\0';
    xTouchConfig.xTouchSerialNumber[0] = '\0';
    xTouchConfig.xTouchPrinterModel[0] = '\0';

    xtouch_form_read_config(config,
                            ssid, sizeof(ssid),
                            password, sizeof(password),
                            xTouchConfig.xTouchHost, sizeof(xTouchConfig.xTouchHost),
                            xTouchConfig.xTouchAccessCode, sizeof(xTouchConfig.xTouchAccessCode),
                            xTouchConfig.xTouchSerialNumber, sizeof(xTouchConfig.xTouchSerialNumber),
                            xTouchConfig.xTouchPrinterModel, sizeof(xTouchConfig.xTouchPrinterModel),
                            otaUrl, sizeof(otaUrl));

    // The name of the printer is not part of the form of the portal: it is
    // only in the file of the configuration.
    xtouch_config_copy(xTouchConfig.xTouchPrinterName, sizeof(xTouchConfig.xTouchPrinterName),
                        config["mqtt"]["printerName"].as<const char *>());

    // The place where the device looks for its updates. Without one in the
    // configuration the device keeps the place it knows.
    if (otaUrl[0] != '\0')
    {
        xtouch_config_copy(xTouchConfig.xTouchOtaUrl, sizeof(xTouchConfig.xTouchOtaUrl), otaUrl);
    }
    else
    {
        xtouch_config_copy(xTouchConfig.xTouchOtaUrl, sizeof(xTouchConfig.xTouchOtaUrl),
                            xtouch_paths_firmware_ota_file);
    }

    return config;
}

#endif
