#ifndef _XLCD_DATASOURCE_BAMBUDDY
#define _XLCD_DATASOURCE_BAMBUDDY

// Bambuddy as a status source.
//
// Two transports are supported:
//
//   MQTT  the device subscribes to "<prefix>/printers/<serial>/status" on the
//         user's broker, where Bambuddy publishes the printer state
//   REST  the device polls "<bambuddy>/api/v1/printers/<id>/status"
//
// Both feed the same model as the printer's own push_status.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFiClient.h>
#include "debug.h"
#include "datasource.h"
#include "ams_data.hpp"
#include "http.hpp"
#include "types.h"
#include "datasource_cloud.hpp"

static PubSubClient xtouch_datasource_client;
static WiFiClient xtouch_datasource_network;
static uint32_t xtouch_datasource_lastPoll = 0;
static uint32_t xtouch_datasource_lastConnect = 0;
static int xtouch_datasource_printerId = 0;
static bool xtouch_datasource_printerIdKnown = false;

// The topic the status is read from. An explicit topic wins, because a Home
// Assistant feed has a layout of its own; otherwise the Bambuddy default
// "<prefix>/printers/<serial>/status" is used.
static inline String xtouch_datasource_topic(void)
{
    if (xTouchConfig.xTouchStatusTopic[0] != '\0')
    {
        return String(xTouchConfig.xTouchStatusTopic);
    }

    const char *prefix = xTouchConfig.xTouchTopicPrefix[0] != '\0' ? xTouchConfig.xTouchTopicPrefix : "bambuddy";
    return String(prefix) + "/printers/" + xTouchConfig.xTouchRemoteSerial + "/status";
}

// Maps the print state word Bambuddy uses onto the device's own states.
static inline void xtouch_datasource_set_print_state(const char *state)
{
    if (state == NULL)
    {
        return;
    }

    if (strcmp(state, "RUNNING") == 0)
    {
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;
    }
    else if (strcmp(state, "PAUSE") == 0)
    {
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_PAUSED;
    }
    else if (strcmp(state, "PREPARE") == 0 || strcmp(state, "SLICING") == 0)
    {
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_PREPARE;
    }
    else if (strcmp(state, "FINISH") == 0)
    {
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_FINISHED;
    }
    else if (strcmp(state, "FAILED") == 0)
    {
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_FAILED;
    }
    else
    {
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_IDLE;
    }
}

// Fills the model from a Bambuddy status payload. The payload carries the
// same field names the printer uses, with the AMS inventory at the root.
static inline void xtouch_datasource_parse_status(JsonVariant root)
{
    if (root.isNull())
    {
        return;
    }

    JsonVariant temperatures = root["temperatures"];

    bambuStatus.bed_temper = temperatures["bed"] | 0.0;
    bambuStatus.bed_target_temper = temperatures["bed_target"] | 0.0;
    bambuStatus.nozzle_temper = temperatures["nozzle"] | 0.0;
    bambuStatus.nozzle_target_temper = temperatures["nozzle_target"] | 0.0;

    if (temperatures.containsKey("chamber"))
    {
        bambuStatus.chamber_temper = temperatures["chamber"] | 0.0;
    }

    bambuStatus.wifi_signal = root["wifi_signal"] | 0;
    bambuStatus.chamberLed = root["chamber_light"] | false;
    bambuStatus.cooling_fan_speed = root["cooling_fan_speed"] | 0;
    bambuStatus.big_fan1_speed = root["big_fan1_speed"] | 0;
    bambuStatus.big_fan2_speed = root["big_fan2_speed"] | 0;
    bambuStatus.printing_speed_lvl = root["speed_level"] | 0;

    // The progress of the running job.
    bambuStatus.mc_print_percent = (int)(root["progress"] | 0.0);
    bambuStatus.current_layer = root["layer_num"] | 0;
    bambuStatus.total_layers = root["total_layers"] | 0;
    bambuStatus.mc_left_time = root["remaining_time"] | 0;

    xtouch_datasource_set_print_state(root["state"] | "");

    if (root.containsKey("tray_now"))
    {
        xtouch_ams_parse_tray_now_json(root["tray_now"]);
    }

    // The AMS inventory and the external spool.
    xtouch_ams_parse_status_payload(root);

    // Bambuddy does not report the AMS hardware switch or the AMS state, so
    // they are assumed to be the normal ones. Without them the load and
    // unload actions would stay disabled for the whole time.
    if (root.containsKey("hw_switch_state"))
    {
        bambuStatus.hw_switch_state = root["hw_switch_state"] | 0;
    }
    else
    {
        bambuStatus.hw_switch_state = 1;
    }

    if (!root.containsKey("ams_status"))
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_IDLE;
    }

    if (root.containsKey("printer_name"))
    {
        strncpy(bambuStatus.printer_type, root["printer_name"] | "", sizeof(bambuStatus.printer_type) - 1);
        bambuStatus.printer_type[sizeof(bambuStatus.printer_type) - 1] = '\0';
    }

    if (root.containsKey("model"))
    {
        strncpy(bambuStatus.subtask_name, root["model"] | "", sizeof(bambuStatus.subtask_name) - 1);
        bambuStatus.subtask_name[sizeof(bambuStatus.subtask_name) - 1] = '\0';
    }

    // The name of the file being printed.
    if (root.containsKey("current_print"))
    {
        strncpy(bambuStatus.gcode_file, root["current_print"] | "", sizeof(bambuStatus.gcode_file) - 1);
        bambuStatus.gcode_file[sizeof(bambuStatus.gcode_file) - 1] = '\0';
    }

    // The serial of the printer the status belongs to, so the device knows
    // which printer it is looking at.
    if (root.containsKey("printer_serial"))
    {
        strncpy(xTouchConfig.xTouchRemoteSerial, root["printer_serial"] | "", sizeof(xTouchConfig.xTouchRemoteSerial) - 1);
        xTouchConfig.xTouchRemoteSerial[sizeof(xTouchConfig.xTouchRemoteSerial) - 1] = '\0';
    }
}

// ---------------------------------------------------------------------------
// MQTT transport

static void xtouch_datasource_onMessage(char *topic, byte *payload, unsigned int length)
{
    (void)topic;

    // A status with a full AMS inventory is larger than the 2 KB the client
    // defaults to, so both the buffer and the document are sized for it.
    DynamicJsonDocument doc(6144);
    if (deserializeJson(doc, payload, length) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Source] Status payload could not be read"));
        return;
    }

    xtouch_datasource_parse_status(doc.as<JsonVariant>());
}

// ---------------------------------------------------------------------------
// REST transport

// Looks up the numeric printer id Bambuddy uses for the configured serial.
static bool xtouch_datasource_resolve_printer_id()
{
    if (xtouch_datasource_printerIdKnown)
    {
        return true;
    }

    if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
    {
        return false;
    }

    String url = String(xTouchConfig.xTouchBambuddyUrl);
    while (url.endsWith("/"))
    {
        url.remove(url.length() - 1);
    }
    url += "/api/v1/printers";

    String body;
    int status = 0;
    if (!xtouch_http_get(url.c_str(), xTouchConfig.xTouchBambuddyApiKey, body, status))
    {
        return false;
    }

    DynamicJsonDocument doc(4096);
    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        return false;
    }

    JsonArray printers = doc.as<JsonArray>();
    for (JsonObject printer : printers)
    {
        const char *serial = printer["serial_number"] | printer["serial"] | printer["printer_serial"] | "";
        if (xTouchConfig.xTouchRemoteSerial[0] != '\0' && strcmp(serial, xTouchConfig.xTouchRemoteSerial) != 0)
        {
            continue;
        }

        xtouch_datasource_printerId = printer["id"] | 0;
        xtouch_datasource_printerIdKnown = true;
        return true;
    }

    return false;
}

static void xtouch_datasource_poll_rest()
{
    if (!xtouch_datasource_resolve_printer_id())
    {
        return;
    }

    String url = String(xTouchConfig.xTouchBambuddyUrl);
    while (url.endsWith("/"))
    {
        url.remove(url.length() - 1);
    }
    url += "/api/v1/printers/";
    url += String(xtouch_datasource_printerId);
    url += "/status";

    String body;
    int status = 0;
    if (!xtouch_http_get(url.c_str(), xTouchConfig.xTouchBambuddyApiKey, body, status))
    {
        return;
    }

    DynamicJsonDocument doc(2048);
    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        return;
    }

    // The REST answer carries the same field names the MQTT one does.
    xtouch_datasource_parse_status(doc.as<JsonVariant>());

    const char *name = doc["name"] | "";
    if (name[0] != '\0')
    {
        strncpy(bambuStatus.printer_type, name, sizeof(bambuStatus.printer_type) - 1);
        bambuStatus.printer_type[sizeof(bambuStatus.printer_type) - 1] = '\0';
    }
}

// ---------------------------------------------------------------------------
// entry points

// Connects to the broker and subscribes to the status topic.
static bool xtouch_datasource_connect(void)
{
    xtouch_datasource_client.setServer(xTouchConfig.xTouchBrokerHost, xTouchConfig.xTouchBrokerPort);
    xtouch_datasource_client.setBufferSize(4096);
    xtouch_datasource_client.setCallback(xtouch_datasource_onMessage);

    String clientId = String("XTOUCH-") + String(esp_random());
    if (!xtouch_datasource_client.connect(clientId.c_str(),
                                         xTouchConfig.xTouchBrokerUser,
                                         xTouchConfig.xTouchBrokerPassword))
    {
        ConsoleError.printf("[XTouch][Source] Broker connection failed: %d\n", xtouch_datasource_client.state());
        return false;
    }

    String topic = xtouch_datasource_topic();
    xtouch_datasource_client.subscribe(topic.c_str());

    ConsoleInfo.printf("[XTouch][Source] Subscribed to %s\n", topic.c_str());
    return true;
}

static void xtouch_datasource_setup()
{
    if (!xtouch_datasource_is_external())
    {
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBU_CLOUD)
    {
        xtouch_datasource_cloud_setup();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_MQTT ||
        xtouch_datasource_mode() == XTOUCH_DATASOURCE_HA_MQTT)
    {
        if (xTouchConfig.xTouchBrokerHost[0] == '\0')
        {
            ConsoleError.println(F("[XTouch][Source] No broker host configured"));
            return;
        }

        xtouch_datasource_lastConnect = millis();
        xtouch_datasource_connect();
    }
}

static void xtouch_datasource_loop()
{
    if (!xtouch_datasource_is_external())
    {
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBU_CLOUD)
    {
        xtouch_datasource_cloud_loop();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_MQTT ||
        xtouch_datasource_mode() == XTOUCH_DATASOURCE_HA_MQTT)
    {
        if (!xtouch_datasource_client.connected())
        {
            // The broker is retried every five seconds, so a server that is
            // down does not keep the device busy.
            uint32_t now = millis();
            if (now - xtouch_datasource_lastConnect < 5000)
            {
                return;
            }

            xtouch_datasource_lastConnect = now;
            xtouch_datasource_connect();
            return;
        }

        xtouch_datasource_client.loop();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_REST)
    {
        uint32_t now = millis();
        if (now - xtouch_datasource_lastPoll < 2000)
        {
            return;
        }
        xtouch_datasource_lastPoll = now;
        xtouch_datasource_poll_rest();
    }
}

#endif
