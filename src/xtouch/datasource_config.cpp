// Persistence of the status source settings.

#include <Arduino.h>
#include "debug.h"
#include "datasource.h"
#include "types.h"
#include "filesystem.h"
#include "paths.h"
#include "secrets.h"

extern "C" void xtouch_datasource_save_config(void)
{
    DynamicJsonDocument settings = xtouch_filesystem_readJson(LittleFS, xtouch_paths_settings, false, 2048);

    settings["dataSource"] = xTouchConfig.xTouchDataSource;
    settings["brokerHost"] = xTouchConfig.xTouchBrokerHost;
    settings["brokerPort"] = xTouchConfig.xTouchBrokerPort;
    settings["brokerUser"] = xTouchConfig.xTouchBrokerUser;
    settings["topicPrefix"] = xTouchConfig.xTouchTopicPrefix;
    settings["remoteSerial"] = xTouchConfig.xTouchRemoteSerial;
    settings["statusTopic"] = xTouchConfig.xTouchStatusTopic;

    // The password of the broker is a secret: it goes into the store of the
    // secrets and not into the file. A secret that cannot be stored stays
    // in the file, so a device with a broken store still reaches its
    // source.
    xtouch_secret_put_in_settings(settings, XTOUCH_SECRET_BROKER_PASSWORD, xTouchConfig.xTouchBrokerPassword);

    // The REST source reads from the same Bambuddy instance as the material
    // catalogue, so both are written here.
    settings["bambuddyUrl"] = xTouchConfig.xTouchBambuddyUrl;
    xtouch_secret_put_in_settings(settings, XTOUCH_SECRET_BAMBU_KEY, xTouchConfig.xTouchBambuddyApiKey);

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_settings, settings);
}
