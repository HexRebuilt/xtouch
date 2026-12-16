#ifndef _XLCD_PRINTERS_LIST_HPP
#define _XLCD_PRINTERS_LIST_HPP

// The list of the printers of the account of BambuBuddy.
//
// The answer of the instance carries every field of every printer of the
// account: thirty fields and more for each one. The device reads two of them
// - the number of the printer and its serial - and the room of the chip does
// not hold the whole answer of an account with many printers.
//
// The filter is what keeps the rest of the answer out of the reader. It is
// the same instrument as the filter of the state of the printer
// (datasource_filter.hpp), and it is built the same way.
//
// The filter of an array is the filter of its first place: the reader of the
// answer uses it for every printer of the list.
//
// The rooms are here, away from the places that read the answer, so that the
// host (test/native/printers_list_test.cpp) can say whether they are big
// enough. A room that is too small does not read the answer at all: the
// answer comes back with "no room", and the device says that there is no
// printer - which is a lie.

#include <ArduinoJson.h>
#include <string.h>

// The room of the filter of the answer.
#define XTOUCH_PRINTERS_FILTER_ROOM 256

// The room of the reader of the answer.
//
// The reader holds the number and the serial of every printer of the list,
// and nothing else. Eight printers fit in it with room to spare.
#define XTOUCH_PRINTERS_LIST_ROOM 1024

// How many printers of the list are read.
#define XTOUCH_PRINTERS_LIST_MAX 8

// The room of the serial of a printer.
//
// The serial of a printer of Bambu is fifteen characters long.
#define XTOUCH_PRINTERS_SERIAL_MAX 24

// A printer of the account.
typedef struct
{
    int id;
    char serial[XTOUCH_PRINTERS_SERIAL_MAX];
} XtouchPrinterEntry;

// Fills the filter of the answer of the instance.
//
// Returns true when the filter did not fit in its room.
static inline bool xtouch_printers_fill_filter(JsonDocument &filter)
{
    JsonArray printers = filter.to<JsonArray>();
    JsonObject printer = printers.add().to<JsonObject>();

    printer["id"] = true;
    printer["serial_number"] = true;

    return filter.overflowed();
}

// Reads the list of the printers of the account.
//
// The answer is read through the filter, so the reader holds the number and
// the serial of every printer and nothing else.
//
// Returns the number of printers that were read, or -1 when the answer is
// not a list of printers.
static inline int xtouch_printers_read(JsonDocument &reader, JsonDocument &filter,
                                        const char *body, size_t length,
                                        XtouchPrinterEntry *out, int max)
{
    if (body == NULL || out == NULL || max <= 0)
    {
        return -1;
    }

    if (xtouch_printers_fill_filter(filter))
    {
        return -1;
    }

    DeserializationError error = deserializeJson(reader, body, length,
                                                 DeserializationOption::Filter(filter));

    if (error != DeserializationError::Ok || reader.overflowed())
    {
        return -1;
    }

    if (!reader.is<JsonArray>())
    {
        return -1;
    }

    JsonArray printers = reader.as<JsonArray>();
    int count = 0;

    for (JsonObject printer : printers)
    {
        if (count >= max)
        {
            break;
        }

        XtouchPrinterEntry *entry = &out[count];

        entry->id = printer["id"] | 0;

        const char *serial = printer["serial_number"] | "";
        strncpy(entry->serial, serial, sizeof(entry->serial) - 1);
        entry->serial[sizeof(entry->serial) - 1] = '\0';

        count++;
    }

    return count;
}

// Finds the printer of the device in the list.
//
// The serial that is wanted is the serial of the printer as the source names
// it. When the device does not know that serial, the first printer of the
// account is the printer of the device: the account of the user holds one
// printer, and the status can be taken from it.
//
// A serial that the account does not hold finds nothing: the printer of the
// device is not in the account, and the status of another printer is not the
// status of the device.
//
// Returns the place of the printer in the list, or -1 when the list is
// empty or does not hold the printer of the device.
static inline int xtouch_printers_find(const XtouchPrinterEntry *list, int count,
                                       const char *wantedSerial)
{
    if (list == NULL || count <= 0)
    {
        return -1;
    }

    if (wantedSerial == NULL || wantedSerial[0] == '\0')
    {
        return 0;
    }

    for (int i = 0; i < count; i++)
    {
        if (strcmp(list[i].serial, wantedSerial) == 0)
        {
            return i;
        }
    }

    return -1;
}

#endif
