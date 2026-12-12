#ifndef _XLCD_CONNECTION
#define _XLCD_CONNECTION

#include "mbedtls/base64.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "xtouch/clock_of_day.h"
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

// How long the device waits before it tries to get back on the network.
//
// The network of the user may go away for a moment: the router may restart
// or the access point may change. The device tries to get back on its own,
// but not in a hurry: a network that is busy is better than a device that
// tears the network up again and again.
#define XTOUCH_WIFI_KEEP_ALIVE_INTERVAL 10000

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

    // The radio does not go to sleep.
    //
    // The device has two things to do at the same time: the page of the setup
    // has to answer the phone at once, and the connection of the printer has
    // to keep its messages coming. With the radio asleep between the beacons
    // of the network, the answer of the device takes a whole second — the
    // phone thinks the page is broken, and the connection of the printer is
    // given up and made again, which is a lot of work for the radio.
    //
    // The device is on the network of the user and not on a battery, so the
    // radio may stay awake.
    WiFi.setSleep(false);

    // The radio listens with a narrow band.
    //
    // A wide band carries more, but it also hears more of the noise around
    // it. A radio that is far from the access point — or a network that is
    // busy — does better with a narrow band: the frames come through with
    // fewer errors, and the device spends less power on the ones that do not.
    //
    // The narrow band is what the radio does by itself, so the call only
    // makes sure of it.
    esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20);

    // The device comes back by itself when the network leaves it.
    //
    // The configuration is never erased: the radio only asks for the network
    // again, with the network it was told about.
    WiFi.setAutoReconnect(true);

    // The reasons the driver gives are listened for, so a network that
    // refuses the device can be told apart from one that is out of reach.
    static bool listening = false;

    if (!listening)
    {
        listening = true;
        esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, xtouch_wifi_event, NULL);
    }

    wl_status_t status = WL_IDLE_STATUS;

    xtouch_heap_trace("the radio asks for the network");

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

    // The network needs a moment to settle before the portal listens on it.
    delay(100);
    lv_label_set_text(introScreenCaption, LV_SYMBOL_WIFI " Connected");
    lv_timer_handler();
    lv_task_handler();
    delay(1000);
    ConsoleInfo.print(F("[XTOUCH][CONNECTION] Connected to the WiFi network with IP: "));
    ConsoleInfo.println(WiFi.localIP());

    // The device asks the network for the time of the day.
    //
    // The clock of the chip decides whether a certificate is good, and a chip
    // whose clock says the first of January of 1970 refuses every certificate
    // of the world. The time of the day comes as soon as the device is on the
    // network, and the device waits for it before it asks a server for
    // anything that is checked.
    xtouch_clock_start();

    xtouch_heap_trace("the network is there");

    return true;
}

// Says that the device is back on the network.
//
// The radio says it by itself, but the device has to know it: the page of
// the setup needs the new address of the portal, and the connection of the
// printer has to be made again.
void xtouch_wifi_network_back()
{
    ConsoleInfo.print(F("[XTOUCH][CONNECTION] The device is back on the network with the IP: "));
    ConsoleInfo.println(WiFi.localIP());
}

// Puts the device back on the network when the network leaves it.
//
// The network of the user may go away for a moment: the router may restart,
// the access point may change or the radio of the device may lose the
// connection for a moment. The device tries to get back on the network by
// itself, with the network it was told about, so the user does not have to
// reset the device to get the page of the setup back.
//
// The configuration is never erased: the device only gives the network up
// for a moment and asks for it again. The network of the user is not changed
// and the password of the network stays where it is.
//
// The function does not wait for the network: the radio asks for it and says
// when it is there, so the screen and the rest of the device go on working
// while the network comes back.
//
// Returns true when the device is on the network.
bool xtouch_wifi_keep_alive()
{
    // The device is asking for the network. It says so when the network takes
    // it back, so the log tells the whole story of the network.
    static bool asking = false;

    if (WiFi.status() == WL_CONNECTED)
    {
        if (asking)
        {
            asking = false;
            xtouch_wifi_network_back();
        }

        return true;
    }

    static uint32_t lastAttempt = 0;
    uint32_t now = millis();

    if ((int32_t)(now - lastAttempt) < XTOUCH_WIFI_KEEP_ALIVE_INTERVAL)
    {
        return false;
    }

    lastAttempt = now;

    // Only the name of the network and its password are wanted here, so only
    // these two are read. The whole configuration is not read: this runs all
    // the time, and the configuration belongs to the parts of the firmware
    // that change it.
    DynamicJsonDocument config = xtouch_filesystem_readJson(LittleFS, xtouch_paths_config, false, 2048);

    const char *ssid = config["ssid"].as<const char *>();

    if (ssid == NULL || ssid[0] == '\0')
    {
        // There is no network to go back to: the device waits for the user.
        return false;
    }

    // The password of the network is in the store of the secrets. A device
    // that was set up with an older firmware may still have it in the file.
    char password[XTOUCH_SECRET_VALUE_MAX];

    if (!xtouch_secret_load(XTOUCH_SECRET_GROUP_DEVICE, XTOUCH_SECRET_WIFI_PASSWORD,
                             password, sizeof(password)))
    {
        const char *stored = config["pwd"].as<const char *>();

        if (stored != NULL && stored[0] != '\0')
        {
            strncpy(password, stored, sizeof(password) - 1);
            password[sizeof(password) - 1] = '\0';
        }
        else
        {
            password[0] = '\0';
        }
    }

    ConsoleInfo.printf("[XTOUCH][CONNECTION] The network \"%s\" was lost, the device tries to get back on it\n",
                        ssid);

    // The radio lets go of the network before it asks for it again. The
    // configuration of the network stays where it is: the device must not
    // forget the network of the user.
    WiFi.disconnect(false, false);
    delay(100);

    // The radio asks for the network by itself and says when it is there, so
    // the device does not wait for it here: the screen and the rest of the
    // device go on working while the network comes back.
    asking = true;

    if (password[0] != '\0')
    {
        WiFi.begin(ssid, password);
    }
    else
    {
        WiFi.begin(ssid);
    }

    return false;
}

#endif
