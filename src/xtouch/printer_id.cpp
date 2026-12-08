// The number Bambuddy gives the printer of the user.
//
// The number is looked up once and remembered: the list of the printers of
// Bambuddy does not change while the device is running, and every path that
// belongs to a printer carries the number of it.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>

#include "debug.h"
#include "http.hpp"
#include "printer_id.h"
#include "types.h"

static int xtouch_printerId = 0;
static bool xtouch_printerIdKnown = false;

extern "C" bool xtouch_printer_id(int *out)
{
    if (xtouch_printerIdKnown)
    {
        if (out != NULL)
        {
            *out = xtouch_printerId;
        }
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

    // The lookup is made from the task of the user interface as well, so it
    // does not wait long: a server on the network of the user answers in a
    // moment, and a server that does not answer is a server that is not
    // there.
    if (!xtouch_http_get(url.c_str(), xTouchConfig.xTouchBambuddyApiKey, body, status, 4000))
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

        xtouch_printerId = printer["id"] | 0;
        xtouch_printerIdKnown = true;

        if (out != NULL)
        {
            *out = xtouch_printerId;
        }

        return true;
    }

    return false;
}

extern "C" void xtouch_printer_id_forget(void)
{
    xtouch_printerId = 0;
    xtouch_printerIdKnown = false;
}
