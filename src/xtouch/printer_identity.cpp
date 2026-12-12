// The question that asks the instance of BambuBuddy who lives at an address.
//
// The story of the question is in printer_identity.hpp and printer_identity.h.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>

#include "bambuddy_paths.hpp"
#include "debug.h"
#include "http.hpp"
#include "printer_identity.h"
#include "types.h"

// The printers of the instance.
//
// The list is small: the account of the user has a few printers, and the list
// is made for the moment of the question and given back. It lives on the
// stack of the question: the memory that is always there has no room to
// spare, and the list is not needed when no question is being made.

// Puts a printer in the list.
//
// Returns false when the list is full.
static bool xtouch_printer_remember(XTouchPrinterOfInstance *printers, int *count,
                                    const char *serial, const char *address, bool virtualPrinter)
{
    if (serial == NULL || serial[0] == '\0' || count == NULL || printers == NULL ||
        *count >= XTOUCH_PRINTERS_MAX)
    {
        return false;
    }

    XTouchPrinterOfInstance &printer = printers[*count];

    strncpy(printer.serial, serial, sizeof(printer.serial) - 1);
    printer.serial[sizeof(printer.serial) - 1] = '\0';

    strncpy(printer.address, address != NULL ? address : "", sizeof(printer.address) - 1);
    printer.address[sizeof(printer.address) - 1] = '\0';

    printer.virtualPrinter = virtualPrinter;

    (*count)++;

    return true;
}

// Reads the printers of the account.
//
// The answer is a list of printers, and every one of them has the address of
// it in the network of the user.
static void xtouch_printer_read_real_printers(XTouchPrinterOfInstance *known, int *count,
                                              const String &body)
{
    DynamicJsonDocument doc(4096);

    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Printer] The list of the printers of BambuBuddy is not valid JSON"));
        return;
    }

    JsonArray printers = doc.as<JsonArray>();

    for (JsonObject printer : printers)
    {
        const char *serial = printer["serial_number"] | printer["serial"] | "";
        const char *address = printer["ip_address"] | printer["address"] | "";

        if (serial[0] != '\0')
        {
            xtouch_printer_remember(known, count, serial, address, false);
        }
    }
}

// Reads the virtual printers of the instance.
//
// A virtual printer is the printer that BambuBuddy runs for the slicer: it
// lives at an address of its own ("bind_ip") and has a serial of its own.
static void xtouch_printer_read_virtual_printers(XTouchPrinterOfInstance *known, int *count,
                                                 const String &body)
{
    DynamicJsonDocument doc(4096);

    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Printer] The list of the virtual printers is not valid JSON"));
        return;
    }

    JsonArray printers = doc["printers"].as<JsonArray>();

    for (JsonObject printer : printers)
    {
        const char *serial = printer["serial"] | "";
        const char *address = printer["bind_ip"] | printer["remote_interface_ip"] | "";

        if (serial[0] != '\0')
        {
            xtouch_printer_remember(known, count, serial, address, true);
        }
    }
}

bool xtouch_printer_identity_ask(const char *bambuddyUrl, const char *address, const char *serial,
                                 int *verdict, char *words, size_t wordsLen)
{
    if (verdict != NULL)
    {
        *verdict = XTOUCH_PRINTER_NOT_KNOWN;
    }

    if (words != NULL && wordsLen > 0)
    {
        words[0] = '\0';
    }

    if (bambuddyUrl == NULL || bambuddyUrl[0] == '\0')
    {
        return false;
    }

    // The list of the printers of the account.
    //
    // The list lives on the stack of the question: the memory that is always
    // there has no room to spare, and the list is not needed when no question
    // is being made.
    XTouchPrinterOfInstance known[XTOUCH_PRINTERS_MAX];
    int count = 0;

    // The printers of the account.
    char path[256];

    if (xtouch_bambuddy_printers_path(path, sizeof(path), bambuddyUrl))
    {
        String &body = xtouch_internet_body();
        int status = 0;

        if (xtouch_http_bambuddy_get(path, xTouchConfig.xTouchBambuddyApiKey, body, status))
        {
            xtouch_printer_read_real_printers(known, &count, body);
        }
        else
        {
            ConsoleError.printf("[XTouch][Printer] BambuBuddy did not answer the list of the printers: %d\n",
                                status);
        }
    }

    // The virtual printers of the account.
    if (xtouch_bambuddy_virtual_printers_path(path, sizeof(path), bambuddyUrl))
    {
        String &body = xtouch_internet_body();
        int status = 0;

        if (xtouch_http_bambuddy_get(path, xTouchConfig.xTouchBambuddyApiKey, body, status))
        {
            xtouch_printer_read_virtual_printers(known, &count, body);
        }
        else
        {
            ConsoleError.printf("[XTouch][Printer] BambuBuddy did not answer the list of the virtual printers: %d\n",
                                status);
        }
    }

    if (count == 0)
    {
        return false;
    }

    int answer = xtouch_printer_verdict(address, serial, known, count);

    if (verdict != NULL)
    {
        *verdict = answer;
    }

    if (words != NULL && wordsLen > 0)
    {
        xtouch_printer_words(answer, address, serial, known, count, words, wordsLen);
    }

    return true;
}
