#ifndef _XLCD_SETTINGS
#define _XLCD_SETTINGS

#include "xtouch/secrets.h"
#include "xtouch/types.h"
#include "xtouch/printer_id.h"
#include "xtouch/instance_pair.hpp"

void xtouch_settings_save(bool onlyRoot = false)
{
    // The document has to hold every setting, including the source
    // credentials. A smaller document silently drops what does not fit.
    DynamicJsonDocument doc(2048);
    doc["backlight"] = xTouchConfig.xTouchBacklightLevel;
    doc["tftOff"] = xTouchConfig.xTouchTFTOFFValue;
    doc["tftInvert"] = xTouchConfig.xTouchTFTInvert;
    doc["ota"] = xTouchConfig.xTouchOTAEnabled;
    doc["wop"] = xTouchConfig.xTouchWakeOnPrint;
    doc["chamberTempDiff"] = xTouchConfig.xTouchChamberSensorReadingDiff;
    doc["chamberTemp"] = xTouchConfig.xTouchChamberSensorEnabled;
    doc["auxFan"] = xTouchConfig.xTouchAuxFanEnabled;
    doc["chamberFan"] = xTouchConfig.xTouchChamberFanEnabled;
    doc["bambuddyUrl"] = xTouchConfig.xTouchBambuddyUrl;
    doc["dataSource"] = xTouchConfig.xTouchDataSource;
    doc["brokerHost"] = xTouchConfig.xTouchBrokerHost;
    doc["brokerPort"] = xTouchConfig.xTouchBrokerPort;
    doc["brokerUser"] = xTouchConfig.xTouchBrokerUser;
    doc["topicPrefix"] = xTouchConfig.xTouchTopicPrefix;
    doc["remoteSerial"] = xTouchConfig.xTouchRemoteSerial;
    doc["statusTopic"] = xTouchConfig.xTouchStatusTopic;
    doc["amsUnits"] = xTouchConfig.xTouchAmsUnits;

    // The key of Bambuddy and the password of the broker are secrets: they
    // go into the store of the secrets and not into the file. A secret that
    // cannot be stored stays in the file, so a device with a broken store
    // still reaches its source.
    xtouch_secret_put_in_settings(doc, XTOUCH_SECRET_BAMBU_KEY, xTouchConfig.xTouchBambuddyApiKey);
    xtouch_secret_put_in_settings(doc, XTOUCH_SECRET_BROKER_PASSWORD, xTouchConfig.xTouchBrokerPassword);

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_settings, doc);
}

void xtouch_settings_loadSettings()
{
    if (!xtouch_filesystem_exist(LittleFS, xtouch_paths_settings))
    {
        xTouchConfig.xTouchBacklightLevel = 128;
        xTouchConfig.xTouchTFTOFFValue = 15;
        xTouchConfig.xTouchTFTInvert = false;
        xTouchConfig.xTouchOTAEnabled = false;
        xTouchConfig.xTouchWakeOnPrint = true;
        xTouchConfig.xTouchChamberSensorReadingDiff = 0;
        xTouchConfig.xTouchChamberSensorEnabled = false;
        xTouchConfig.xTouchAuxFanEnabled = false;
        xTouchConfig.xTouchChamberFanEnabled = false;
        xtouch_settings_save(true);
    }

    DynamicJsonDocument settings = xtouch_filesystem_readJson(LittleFS, xtouch_paths_settings, false, 2048);

    xTouchConfig.xTouchBacklightLevel = settings.containsKey("backlight") ? settings["backlight"].as<int>() : 128;
    xTouchConfig.xTouchTFTOFFValue = settings.containsKey("tftOff") ? settings["tftOff"].as<int>() : 15;
    xTouchConfig.xTouchTFTInvert = settings.containsKey("tftInvert") ? settings["tftInvert"].as<bool>() : false;
    xTouchConfig.xTouchOTAEnabled = settings.containsKey("ota") ? settings["ota"].as<bool>() : false;
    xTouchConfig.xTouchWakeOnPrint = settings.containsKey("wop") ? settings["wop"].as<bool>() : true;
    xTouchConfig.xTouchChamberSensorReadingDiff = settings.containsKey("chamberTempDiff") ? settings["chamberTempDiff"].as<int8_t>() : 0;
    xTouchConfig.xTouchChamberSensorEnabled = settings.containsKey("chamberTemp") ? settings["chamberTemp"].as<bool>() : false;
    xTouchConfig.xTouchAuxFanEnabled = settings.containsKey("auxFan") ? settings["auxFan"].as<bool>() : false;
    xTouchConfig.xTouchChamberFanEnabled = settings.containsKey("chamberFan") ? settings["chamberFan"].as<bool>() : false;
    xTouchConfig.xTouchBambuddyUrl[0] = '\0';
    xTouchConfig.xTouchBambuddyApiKey[0] = '\0';
    xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_PRINTER;
    xTouchConfig.xTouchBrokerHost[0] = '\0';
    xTouchConfig.xTouchBrokerPort = 1883;
    xTouchConfig.xTouchBrokerUser[0] = '\0';
    xTouchConfig.xTouchBrokerPassword[0] = '\0';
    xTouchConfig.xTouchTopicPrefix[0] = '\0';
    xTouchConfig.xTouchRemoteSerial[0] = '\0';
    xTouchConfig.xTouchStatusTopic[0] = '\0';
    xTouchConfig.xTouchAmsUnits = 0;

    if (settings.containsKey("dataSource"))
    {
        xTouchConfig.xTouchDataSource = settings["dataSource"].as<int>();
    }

    struct
    {
        const char *key;
        char *target;
        size_t size;
    } stringSettings[] = {
        {"bambuddyUrl", xTouchConfig.xTouchBambuddyUrl, sizeof(xTouchConfig.xTouchBambuddyUrl)},
        {"brokerHost", xTouchConfig.xTouchBrokerHost, sizeof(xTouchConfig.xTouchBrokerHost)},
        {"brokerUser", xTouchConfig.xTouchBrokerUser, sizeof(xTouchConfig.xTouchBrokerUser)},
        {"topicPrefix", xTouchConfig.xTouchTopicPrefix, sizeof(xTouchConfig.xTouchTopicPrefix)},
        {"remoteSerial", xTouchConfig.xTouchRemoteSerial, sizeof(xTouchConfig.xTouchRemoteSerial)},
        {"statusTopic", xTouchConfig.xTouchStatusTopic, sizeof(xTouchConfig.xTouchStatusTopic)},
    };

    for (size_t i = 0; i < sizeof(stringSettings) / sizeof(stringSettings[0]); i++)
    {
        if (!settings.containsKey(stringSettings[i].key))
        {
            continue;
        }

        String value = settings[stringSettings[i].key].as<String>();
        strncpy(stringSettings[i].target, value.c_str(), stringSettings[i].size - 1);
        stringSettings[i].target[stringSettings[i].size - 1] = '\0';
    }

    // The secrets of the settings are not in the file: they are in the
    // store of the secrets. A device that was set up with an older
    // firmware has them in the file: they move to the store here, and the
    // file is written again without them.
    if (xtouch_secret_migrate_settings(settings) > 0)
    {
        xtouch_filesystem_writeJson(LittleFS, xtouch_paths_settings, settings);
    }

    xtouch_secret_give_to_settings(xTouchConfig.xTouchBambuddyApiKey, sizeof(xTouchConfig.xTouchBambuddyApiKey),
                                   xTouchConfig.xTouchBrokerPassword, sizeof(xTouchConfig.xTouchBrokerPassword));

    // A device whose store of secrets is broken keeps the secret of the
    // source in the file of the settings: the store did not take it, and the
    // file is the only place it is left. The store does not know it, so the
    // file is read here, or the device would not reach its source at all.
    if (xTouchConfig.xTouchBambuddyApiKey[0] == '\0')
    {
        const char *key = settings[XTOUCH_SECRET_BAMBU_KEY].as<const char *>();

        if (key != NULL && key[0] != '\0')
        {
            strncpy(xTouchConfig.xTouchBambuddyApiKey, key,
                    sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1);
            xTouchConfig.xTouchBambuddyApiKey[sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1] = '\0';
        }
    }

    if (xTouchConfig.xTouchBrokerPassword[0] == '\0')
    {
        const char *password = settings[XTOUCH_SECRET_BROKER_PASSWORD].as<const char *>();

        if (password != NULL && password[0] != '\0')
        {
            strncpy(xTouchConfig.xTouchBrokerPassword, password,
                    sizeof(xTouchConfig.xTouchBrokerPassword) - 1);
            xTouchConfig.xTouchBrokerPassword[sizeof(xTouchConfig.xTouchBrokerPassword) - 1] = '\0';
        }
    }

    if (settings.containsKey("brokerPort"))
    {
        xTouchConfig.xTouchBrokerPort = settings["brokerPort"].as<int>();
    }

    if (settings.containsKey("amsUnits"))
    {
        xTouchConfig.xTouchAmsUnits = settings["amsUnits"].as<int>();
    }

    // The printer has at most four AMS units. A file that says more is a
    // file that was written by something else.
    if (xTouchConfig.xTouchAmsUnits < 0)
    {
        xTouchConfig.xTouchAmsUnits = 0;
    }
    if (xTouchConfig.xTouchAmsUnits > XTOUCH_AMS_MAX_UNITS)
    {
        xTouchConfig.xTouchAmsUnits = XTOUCH_AMS_MAX_UNITS;
    }

    bool isTFTFlipped = xtouch_screen_getTFTFlip();
    tft.setRotation(isTFTFlipped ? 3 : 1);
    x_touch_touchScreen.setRotation(isTFTFlipped ? 3 : 1);
    xtouch_screen_setBrightness(xTouchConfig.xTouchBacklightLevel);

    xtouch_screen_invertColors();

    // The number that Bambuddy gives to the printer belongs to the printer
    // and to the address of Bambuddy. When either of them changes, the
    // number is looked up again.
    xtouch_printer_id_forget();

    // The address of the instance and its key are put in one piece.
    //
    // The task of the instance is asking the instance at this moment, and a
    // reader that took the address and the key at two different moments could
    // get the address of one instance and the key of another one.
    xtouch_instance_pair_set(xTouchConfig.xTouchBambuddyUrl,
                             xTouchConfig.xTouchBambuddyApiKey);
}

#endif