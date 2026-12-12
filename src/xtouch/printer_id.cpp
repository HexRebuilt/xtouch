// The number Bambuddy gives the printer of the user.
//
// The number is looked up once and remembered: the list of the printers of
// Bambuddy does not change while the device is running, and every path that
// belongs to a printer carries the number of it.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>

#include "debug.h"
#include "bambuddy_paths.hpp"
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

    // The list of the printers is at the address with a bar at the end. The
    // address without it is answered with a move, and the move is followed
    // by the helper of the network - but the bar is cheaper.
    char path[256];

    if (!xtouch_bambuddy_printers_path(path, sizeof(path), xTouchConfig.xTouchBambuddyUrl))
    {
        return false;
    }
    String &body = xtouch_internet_body();
    int status = 0;

    // The instance of BambuBuddy that is on the internet asks its own
    // printer and waits for the answer, and the answer takes twenty seconds
    // and more. The question is made from the task of the user interface as
    // well, so the screen waits for it - but a question that gives up too
    // early never reaches the answer.
    if (!xtouch_http_bambuddy_get(path, xTouchConfig.xTouchBambuddyApiKey, body, status))
    {
        ConsoleError.printf("[XTouch][Objects] Bambuddy did not answer the list of the printers: %d\n",
                            status);
        return false;
    }

    DynamicJsonDocument doc(4096);
    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Objects] The list of the printers of Bambuddy is not valid JSON"));
        return false;
    }

    JsonArray printers = doc.as<JsonArray>();

    ConsoleInfo.printf("[XTouch][Objects] Bambuddy answered with %d printers\n", (int)printers.size());

    bool first = true;

    for (JsonObject printer : printers)
    {
        const char *serial = printer["serial_number"] | printer["serial"] | printer["printer_serial"] | "";

        if (first)
        {
            // The serial of the first printer is written down, because the
            // device cannot find the printer of the user when the account
            // and the device do not name the same printer.
            //
            // The serial that the device wants is the one of the printer it
            // was set up with, and not the one of the account of the cloud
            // when the printer is watched through BambuBuddy.
            const char *wanted = xTouchConfig.xTouchRemoteSerial[0] != '\0'
                                     ? xTouchConfig.xTouchRemoteSerial
                                     : xTouchConfig.xTouchSerialNumber;

            ConsoleInfo.printf("[XTouch][Objects] the first printer of BambuBuddy is %s, the device wants %s\n",
                                serial, wanted);
            first = false;
        }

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
