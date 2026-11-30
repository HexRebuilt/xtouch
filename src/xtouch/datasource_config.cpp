// Persistence of the status source settings.

#include <Arduino.h>
#include "debug.h"
#include "datasource.h"
#include "types.h"
#include "filesystem.h"
#include "paths.h"

extern "C" void xtouch_datasource_save_config(void)
{
    DynamicJsonDocument settings = xtouch_filesystem_readJson(LittleFS, xtouch_paths_settings, false, 2048);

    settings["dataSource"] = xTouchConfig.xTouchDataSource;
    settings["brokerHost"] = xTouchConfig.xTouchBrokerHost;
    settings["brokerPort"] = xTouchConfig.xTouchBrokerPort;
    settings["brokerUser"] = xTouchConfig.xTouchBrokerUser;
    settings["brokerPassword"] = xTouchConfig.xTouchBrokerPassword;
    settings["topicPrefix"] = xTouchConfig.xTouchTopicPrefix;
    settings["remoteSerial"] = xTouchConfig.xTouchRemoteSerial;
    settings["statusTopic"] = xTouchConfig.xTouchStatusTopic;

    // The REST source reads from the same Bambuddy instance as the material
    // catalogue, so both are written here.
    settings["bambuddyUrl"] = xTouchConfig.xTouchBambuddyUrl;
    settings["bambuddyKey"] = xTouchConfig.xTouchBambuddyApiKey;

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_settings, settings);
}
