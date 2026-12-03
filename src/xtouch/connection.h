#ifndef _XLCD_CONNECTION
#define _XLCD_CONNECTION

#include "mbedtls/base64.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "xtouch/config.h"

// The number of times the device tries to reach the network.
//
// A network that is made of more than one access point (a mesh) refuses the
// first try now and then: the device tries again and the second try usually
// works.
#define XTOUCH_WIFI_ATTEMPTS 3

// The time the device waits for a retry.
//
// The first try waits as long as the configuration asks for. A retry does
// not have to wait that long: the device is already close to the network.
#define XTOUCH_WIFI_RETRY_TIMEOUT 8000

// The reason the driver gives for leaving a network.
//
// The driver only tells the reason through an event, so the event is
// listened for once. The reason is the only way to tell a wrong password
// from a network that is out of reach.
static void xtouch_wifi_event(void *argument, esp_event_base_t base, int32_t id, void *data)
{
    (void)argument;

    if (base != WIFI_EVENT || id != WIFI_EVENT_STA_DISCONNECTED)
    {
        return;
    }

    wifi_event_sta_disconnected_t *event = (wifi_event_sta_disconnected_t *)data;

    // 202 means the password was refused, 201 means the access point did
    // not answer, 4 means the connection was lost.
    ConsoleInfo.printf("[XTOUCH][CONNECTION] The network was left, the reason is %d\n",
                        (int)event->reason);
}

// Connects the device to the network it was told about.
//
// Returns true when the device is on the network. The function gives up
// after the time the configuration asks for and leaves the device alone, so
// the caller can open the access point of the device instead of waiting
// forever.
bool xtouch_wifi_setup()
{
    DynamicJsonDocument wifiConfig = xtouch_load_config();

    const char *ssid = wifiConfig["ssid"].as<const char *>();
    const char *password = wifiConfig["pwd"].as<const char *>();

    if (ssid == NULL || ssid[0] == '\0')
    {
        // Nothing was set up yet: the device opens an access point of its
        // own and waits for a phone.
        lv_label_set_text(introScreenCaption, LV_SYMBOL_WIFI " No network yet");
        lv_obj_set_style_text_color(introScreenCaption, lv_color_hex(0xFF9500), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_timer_handler();
        lv_task_handler();
        return false;
    }

    int timeout = wifiConfig.containsKey("timeout") ? wifiConfig["timeout"].as<int>() : 15000;

    // The name of the network is not a secret: the user needs to see which
    // network the device is on. The password is never written to the log.
    ConsoleInfo.printf("[XTOUCH][CONNECTION] The network is \"%s\"\n", ssid);

    if (timeout < 1000)
    {
        timeout = 1000;
    }
    if (timeout > 60000)
    {
        timeout = 60000;
    }

    WiFi.mode(WIFI_STA);

    // The reasons the driver gives are listened for, so a network that
    // refuses the device can be told apart from one that is out of reach.
    static bool listening = false;

    if (!listening)
    {
        listening = true;
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, xtouch_wifi_event, NULL);
    }

    wl_status_t status = WL_IDLE_STATUS;

    // The device tries a few times: a network that is made of more than one
    // access point refuses the first try now and then.
    for (int attempt = 1; attempt <= XTOUCH_WIFI_ATTEMPTS; attempt++)
    {
        int attemptTimeout = (attempt == 1) ? timeout : XTOUCH_WIFI_RETRY_TIMEOUT;

        if (password != NULL && password[0] != '\0')
        {
            WiFi.begin(ssid, password);
        }
        else
        {
            // A network without a password.
            WiFi.begin(ssid);
        }

        ConsoleInfo.printf("[XTOUCH][CONNECTION] Connecting to WiFi .. (try %d of %d)\n",
                            attempt, XTOUCH_WIFI_ATTEMPTS);

        lv_label_set_text(introScreenCaption, LV_SYMBOL_WIFI " Connecting");
        lv_obj_set_style_text_color(introScreenCaption, lv_color_hex(0x555555), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_timer_handler();
        lv_task_handler();

        uint32_t deadline = millis() + (uint32_t)attemptTimeout;
        status = WiFi.status();

        while (status != WL_CONNECTED && (int32_t)(millis() - deadline) < 0)
        {
            const char *statusText = LV_SYMBOL_WIFI " Connecting";
            lv_color_t statusColor = lv_color_hex(0x555555);

            switch (status)
            {
            case WL_NO_SSID_AVAIL:
                statusText = LV_SYMBOL_WARNING " No such network";
                statusColor = lv_color_hex(0xff0000);
                break;

            case WL_CONNECT_FAILED:
            case WL_DISCONNECTED:
                statusText = LV_SYMBOL_WARNING " No network";
                statusColor = lv_color_hex(0xff0000);
                break;

            default:
                break;
            }

            lv_label_set_text(introScreenCaption, statusText);
            lv_obj_set_style_text_color(introScreenCaption, statusColor, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_timer_handler();
            lv_task_handler();
            delay(32);

            status = WiFi.status();
        }

        if (status == WL_CONNECTED)
        {
            break;
        }

        ConsoleError.printf("[XTOUCH][CONNECTION] The network \"%s\" did not answer, status %d\n",
                             ssid, (int)status);

        if (attempt < XTOUCH_WIFI_ATTEMPTS)
        {
            // The radio lets go of the network before the next try, so the
            // driver starts from a clean state.
            WiFi.disconnect();
            delay(1000);
        }
    }

    if (status != WL_CONNECTED)
    {
        // The device could not reach the network. The configuration is kept,
        // so the user can try again, and the access point of the device
        // opens so the network can be set up from a phone.
        ConsoleError.printf("[XTOUCH][CONNECTION] The network \"%s\" could not be reached\n", ssid);
        lv_label_set_text(introScreenCaption, LV_SYMBOL_WARNING " No network");
        lv_obj_set_style_text_color(introScreenCaption, lv_color_hex(0xff0000), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_timer_handler();
        lv_task_handler();
        WiFi.disconnect();
        return false;
    }

    WiFi.setTxPower(WIFI_POWER_19_5dBm); // https://github.com/G6EJD/ESP32-8266-Adjust-WiFi-RF-Power-Output/blob/main/README.md

    delay(1000);
    lv_label_set_text(introScreenCaption, LV_SYMBOL_WIFI " Connected");
    lv_timer_handler();
    lv_task_handler();
    delay(1000);
    ConsoleInfo.print(F("[XTOUCH][CONNECTION] Connected to the WiFi network with IP: "));
    ConsoleInfo.println(WiFi.localIP());

    return true;
}

#endif
