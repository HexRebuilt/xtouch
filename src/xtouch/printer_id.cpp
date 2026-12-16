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
#include "printers_list.hpp"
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

    // The list of the printers is read through a filter that keeps the
    // number and the serial of every printer and nothing else: the answer
    // of the instance carries every field of every printer of the account,
    // and the room of the chip does not hold that.
    StaticJsonDocument<XTOUCH_PRINTERS_FILTER_ROOM> filter;
    StaticJsonDocument<XTOUCH_PRINTERS_LIST_ROOM> reader;

    XtouchPrinterEntry list[XTOUCH_PRINTERS_LIST_MAX];

    int count = xtouch_printers_read(reader, filter, body.c_str(), body.length(),
                                      list, XTOUCH_PRINTERS_LIST_MAX);

    if (count < 0)
    {
        ConsoleError.println(F("[XTouch][Objects] The list of the printers of Bambuddy is not valid JSON"));
        return false;
    }

    ConsoleInfo.printf("[XTouch][Objects] Bambuddy answered with %d printers\n", count);

    // The serial that the device wants is the one of the printer it
    // was set up with, and not the one of the account of the cloud
    // when the printer is watched through BambuBuddy.
    //
    // The serial that the source names comes first, and the serial of the
    // printer the device was set up with is the second one. When neither of
    // them is known, the first printer of the account is the printer of the
    // device.
    const char *wanted = xTouchConfig.xTouchRemoteSerial[0] != '\0'
                             ? xTouchConfig.xTouchRemoteSerial
                             : xTouchConfig.xTouchSerialNumber;

    int place = xtouch_printers_find(list, count, wanted);

    if (place < 0)
    {
        ConsoleError.printf("[XTouch][Objects] Bambuddy does not hold the printer %s\n", wanted);
        return false;
    }

    ConsoleInfo.printf("[XTouch][Objects] the printer of the device is %s, the number is %d\n",
                        list[place].serial, list[place].id);

    xtouch_printerId = list[place].id;
    xtouch_printerIdKnown = true;

    if (out != NULL)
    {
        *out = xtouch_printerId;
    }

    return true;
}

extern "C" void xtouch_printer_id_forget(void)
{
    xtouch_printerId = 0;
    xtouch_printerIdKnown = false;
}
