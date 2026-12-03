#ifndef _XLCD_JSONCONFIG
#define _XLCD_JSONCONFIG

#include <ArduinoJson.h>
#include <string.h>
#include "filesystem.h"
#include "paths.h"
#include "provision_form.hpp"
#include "secrets.h"
#include "types.h"
#include "cloud.h"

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
  },
  "cloud": {
    "region": "world",
    "email": "user@example.org",
    "password": "the password of the account"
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

    XTouchFormFields fields;
    memset(&fields, 0, sizeof(fields));

    // The fields are emptied first, so a configuration that is only half
    // there cannot leave the old value of a field behind.
    xTouchConfig.xTouchHost[0] = '\0';
    xTouchConfig.xTouchAccessCode[0] = '\0';
    xTouchConfig.xTouchSerialNumber[0] = '\0';
    xTouchConfig.xTouchPrinterModel[0] = '\0';
    xTouchConfig.xTouchCloudRegion[0] = '\0';
    xTouchConfig.xTouchCloudEmail[0] = '\0';
    xTouchConfig.xTouchCloudPassword[0] = '\0';

    xtouch_form_read_config(config, fields);

    // The secrets of the device are not in the file: they are in the store
    // of the secrets. A device that was set up with an older firmware has
    // them in the file: they move to the store here, and the file is
    // written again without them.
    if (xtouch_secret_migrate_config(config) > 0)
    {
        xtouch_filesystem_writeJson(LittleFS, xtouch_paths_config, config);
    }

    // The secrets come from the store, so the device has them even when
    // the file does not carry them any more. The document keeps them in
    // memory, so the parts of the firmware that read the document find
    // them.
    xtouch_secret_give_to_fields(fields);
    xtouch_secret_give_to_document(config);

    // The name of the printer is not part of the form of the portal: it is
    // only in the file of the configuration.
    xtouch_config_copy(xTouchConfig.xTouchPrinterName, sizeof(xTouchConfig.xTouchPrinterName),
                        config["mqtt"]["printerName"].as<const char *>());

    xtouch_config_copy(xTouchConfig.xTouchHost, sizeof(xTouchConfig.xTouchHost), fields.host);
    xtouch_config_copy(xTouchConfig.xTouchAccessCode, sizeof(xTouchConfig.xTouchAccessCode), fields.accessCode);
    xtouch_config_copy(xTouchConfig.xTouchSerialNumber, sizeof(xTouchConfig.xTouchSerialNumber), fields.serial);
    xtouch_config_copy(xTouchConfig.xTouchPrinterModel, sizeof(xTouchConfig.xTouchPrinterModel), fields.model);

    // The account of the cloud: with it the device can be paired with a
    // printer without typing the code of the printer by hand.
    xtouch_config_copy(xTouchConfig.xTouchCloudRegion, sizeof(xTouchConfig.xTouchCloudRegion), fields.cloudRegion);
    xtouch_config_copy(xTouchConfig.xTouchCloudEmail, sizeof(xTouchConfig.xTouchCloudEmail), fields.cloudEmail);
    xtouch_config_copy(xTouchConfig.xTouchCloudPassword, sizeof(xTouchConfig.xTouchCloudPassword), fields.cloudPassword);

    // The place where the device looks for its updates. Without one in the
    // configuration the device keeps the place it knows.
    if (fields.otaUrl[0] != '\0')
    {
        xtouch_config_copy(xTouchConfig.xTouchOtaUrl, sizeof(xTouchConfig.xTouchOtaUrl), fields.otaUrl);
    }
    else
    {
        xtouch_config_copy(xTouchConfig.xTouchOtaUrl, sizeof(xTouchConfig.xTouchOtaUrl),
                            xtouch_paths_firmware_ota_file);
    }

    // The printer of the account of the cloud is not in the file: it is in
    // the pair of the device. Reading the configuration again must not throw
    // it away, or the device would forget its printer.
    xtouch_cloud_restore_pair();

    return config;
}

#endif
