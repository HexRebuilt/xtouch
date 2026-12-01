#ifndef _XLCD_CONNECTION
#define _XLCD_CONNECTION

#include "mbedtls/base64.h"
#include "xtouch/config.h"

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

    if (timeout < 1000)
    {
        timeout = 1000;
    }
    if (timeout > 60000)
    {
        timeout = 60000;
    }

    WiFi.mode(WIFI_STA);

    if (password != NULL && password[0] != '\0')
    {
        WiFi.begin(ssid, password);
    }
    else
    {
        // A network without a password.
        WiFi.begin(ssid);
    }

    ConsoleInfo.println(F("[XTOUCH][CONNECTION] Connecting to WiFi .."));

    lv_label_set_text(introScreenCaption, LV_SYMBOL_WIFI " Connecting");
    lv_obj_set_style_text_color(introScreenCaption, lv_color_hex(0x555555), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_timer_handler();
    lv_task_handler();

    uint32_t deadline = millis() + (uint32_t)timeout;
    wl_status_t status = WiFi.status();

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

    if (status != WL_CONNECTED)
    {
        // The device could not reach the network. The configuration is kept,
        // so the user can try again, and the access point of the device
        // opens so the network can be set up from a phone.
        ConsoleError.println(F("[XTOUCH][CONNECTION] The network could not be reached"));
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
