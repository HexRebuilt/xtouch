#ifndef _XLCD_DATASOURCE_CLOUD
#define _XLCD_DATASOURCE_CLOUD

// The status that comes from the Bambu Cloud.
//
// The cloud publishes the status of the printers of the account on a server
// of its own. The device signs in with the account of the user, subscribes to
// the status of the printer it is paired with and reads the same payload the
// printer itself publishes.
//
// The certificate of the cloud is pinned, so the token of the account only
// ever goes to the cloud.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFiClientSecure.h>

#include "bbl-certs.h"
#include "cloud.h"
#include "cloud_core.hpp"
#include "datasource.h"
#include "debug.h"

// The reader of the payload of the printer. It lives in mqtt.h, which is
// included before this file.
void xtouch_mqtt_processPushStatus(JsonDocument &incomingJson);

static WiFiClientSecure xtouch_datasource_cloudSecure;
static PubSubClient xtouch_datasource_cloudClient(xtouch_datasource_cloudSecure);

static uint32_t xtouch_datasource_cloudLastConnect = 0;

// The topic the cloud publishes the status of the printer on.
static String xtouch_datasource_cloud_topic(void)
{
    return String("device/") + xtouch_cloud_paired_id() + String("/status");
}

// The status of the printer, as the cloud publishes it. It is the same
// payload the printer publishes itself, so the same reader serves both.
static void xtouch_datasource_cloud_on_message(char *topic, byte *payload, unsigned int length)
{
    (void)topic;

    // A status with a full AMS inventory is large, so the document is sized
    // for it.
    DynamicJsonDocument doc(6144);
    if (deserializeJson(doc, payload, length) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Cloud] The status could not be read"));
        return;
    }

    xtouch_mqtt_processPushStatus(doc);
}

// Sets the client up: the server of the cloud, the size of the buffer for
// the status and the reader of the status.
//
// The buffer is made once: the status of a printer with four AMS units is
// larger than the buffer PubSubClient keeps by itself.
static void xtouch_datasource_cloud_configure(void)
{
    int region = xtouch_cloud_region(xTouchConfig.xTouchCloudRegion);

    xtouch_datasource_cloudSecure.setCACert(region == XTOUCH_CLOUD_REGION_CHINA ? cn_mqtt_bambulab_com : us_mqtt_bambulab_com);
    xtouch_datasource_cloudSecure.setTimeout(15000);

    xtouch_datasource_cloudClient.setServer(xtouch_cloud_mqtt_host(region), 8883);
    xtouch_datasource_cloudClient.setBufferSize(6144);
    xtouch_datasource_cloudClient.setCallback(xtouch_datasource_cloud_on_message);
    xtouch_datasource_cloudClient.setKeepAlive(30);
}

// Signs in when needed and connects to the server of the cloud.
static bool xtouch_datasource_cloud_connect(void)
{
    if (!xtouch_cloud_signed_in())
    {
        if (!xtouch_cloud_sign_in())
        {
            ConsoleError.printf("[XTouch][Cloud] The account could not be used: %d\n", (int)xtouch_cloud_error());
            return false;
        }
    }

    String clientId = String("XTOUCH-") + String(esp_random());

    if (!xtouch_datasource_cloudClient.connect(clientId.c_str(), xtouch_cloud_username(), xtouch_cloud_token()))
    {
        int state = xtouch_datasource_cloudClient.state();

        // A token the cloud does not accept is of no use: the device throws
        // it away and signs in again the next time it tries.
        if (state == MQTT_CONNECT_BAD_CREDENTIALS || state == MQTT_CONNECT_UNAUTHORIZED)
        {
            xtouch_cloud_sign_out();
        }

        ConsoleError.printf("[XTouch][Cloud] The connection to the cloud failed: %d\n", state);
        return false;
    }

    String topic = xtouch_datasource_cloud_topic();
    xtouch_datasource_cloudClient.subscribe(topic.c_str());

    ConsoleInfo.printf("[XTouch][Cloud] Listening to %s\n", topic.c_str());
    return true;
}

// The device starts watching the status of the printer of the account.
static void xtouch_datasource_cloud_setup(void)
{
    if (!xtouch_cloud_paired())
    {
        ConsoleError.println(F("[XTouch][Cloud] The device is not paired with a printer"));
        return;
    }

    xtouch_datasource_cloud_configure();

    xtouch_datasource_cloudLastConnect = millis();
    xtouch_datasource_cloud_connect();
}

// Keeps the connection to the cloud alive.
static void xtouch_datasource_cloud_loop(void)
{
    if (xtouch_datasource_cloudClient.connected())
    {
        xtouch_datasource_cloudClient.loop();
        return;
    }

    // The cloud is tried again every five seconds, so a server that is down
    // does not keep the device busy.
    uint32_t now = millis();
    if (now - xtouch_datasource_cloudLastConnect < 5000)
    {
        return;
    }

    xtouch_datasource_cloudLastConnect = now;

    // A token that the cloud does not accept any more is not worth keeping:
    // the device signs in again.
    xtouch_datasource_cloud_connect();
}

#endif
