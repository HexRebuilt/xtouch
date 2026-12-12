#ifndef _XLCD_BAMBUDDY_COMMAND
#define _XLCD_BAMBUDDY_COMMAND

// The commands of the device, when the printer is reached through the API of
// BambuBuddy.
//
// The commands of the device are written in the language of the printer: the
// MQTT of Bambu. The API of BambuBuddy has an address of its own for every
// command, and this file is the map between the two.
//
// The file is free of the chip: it can be tried on the machine of the
// developer, with no printer and with no network.

#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

// The room of the address of a command.
#define XTOUCH_BAMBUDDY_COMMAND_PATH 128

// The room of the body of a command.
#define XTOUCH_BAMBUDDY_COMMAND_BODY 256

// What a command of the device becomes when it goes through the API.
struct XTouchBambuddyCommand
{
    // The path of the address, with the number of the printer in it:
    // "/api/v1/printers/1/print/skip-objects".
    char path[XTOUCH_BAMBUDDY_COMMAND_PATH];

    // The body of the question, when the command has one.
    char body[XTOUCH_BAMBUDDY_COMMAND_BODY];

    // True when the question has a body.
    bool hasBody;

    // True when the API of BambuBuddy knows the command.
    bool known;
};

// Writes the path of a command of the API.
//
// The path is the part of the address that comes after the name of the
// instance: "/api/v1/printers/1/print/pause".
//
// Returns false when the path does not fit.
inline bool xtouch_bambuddy_command_path(char *out, size_t outLen, int printerId, const char *tail)
{
    if (out == NULL || outLen == 0 || printerId <= 0 || tail == NULL)
    {
        return false;
    }

    int written = snprintf(out, outLen, "/api/v1/printers/%d%s", printerId, tail);

    return written > 0 && (size_t)written < outLen;
}

// The list of the objects that are to be skipped.
//
// The API of BambuBuddy takes a bare list of numbers: [504, 505]. The
// numbers are the ones of the objects of the plate.
//
// Returns false when the list does not fit or when there is nothing in it.
inline bool xtouch_bambuddy_command_skip_body(char *out, size_t outLen, JsonVariant ids)
{
    if (out == NULL || outLen == 0 || ids.isNull())
    {
        return false;
    }

    size_t used = 0;
    out[used++] = '[';

    int count = ids.size();

    for (int index = 0; index < count; index++)
    {
        int number = ids[index].as<int>();

        if (number <= 0)
        {
            return false;
        }

        int written = snprintf(out + used, outLen - used, "%s%d", used > 1 ? "," : "", number);

        if (written < 0 || (size_t)written >= outLen - used)
        {
            return false;
        }

        used += (size_t)written;
    }

    if (used < 2)
    {
        // The list is empty: there is nothing to skip.
        return false;
    }

    out[used++] = ']';
    out[used] = '\0';

    return true;
}

// The map between a command of the device and an address of the API.
//
// The request is the command as the device writes it for the MQTT of the
// printer. The answer is the path of the address of the API, the body of the
// question when there is one, and the word whether the API knows the command
// at all.
//
// A command that the API does not know is not a command that goes out
// somewhere else: the device says that it cannot do it, instead of saying
// that it did.
inline bool xtouch_bambuddy_command_map(const char *request, int printerId, XTouchBambuddyCommand *out)
{
    if (request == NULL || out == NULL || printerId <= 0)
    {
        return false;
    }

    memset(out, 0, sizeof(*out));

    DynamicJsonDocument doc(1024);

    if (deserializeJson(doc, request) != DeserializationError::Ok)
    {
        return false;
    }

    const char *printCommand = doc["print"]["command"] | "";
    const char *systemCommand = doc["system"]["command"] | "";

    // The objects of the plate that are to be skipped.
    if (strcmp(printCommand, "skip_objects") == 0)
    {
        if (!xtouch_bambuddy_command_skip_body(out->body, sizeof(out->body), doc["print"]["obj_list"]))
        {
            return false;
        }

        out->hasBody = true;

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, "/print/skip-objects"))
        {
            return false;
        }

        out->known = true;
        return true;
    }

    // The print is stopped, held or let go.
    if (strcmp(printCommand, "stop") == 0 ||
        strcmp(printCommand, "pause") == 0 ||
        strcmp(printCommand, "resume") == 0)
    {
        char tail[32];
        snprintf(tail, sizeof(tail), "/print/%s", printCommand);

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, tail))
        {
            return false;
        }

        out->known = true;
        return true;
    }

    // The speed of the print.
    if (strcmp(printCommand, "print_speed") == 0)
    {
        int level = doc["print"]["param"].as<int>();

        if (level < 1 || level > 4)
        {
            return false;
        }

        char tail[48];
        snprintf(tail, sizeof(tail), "/print-speed?mode=%d", level);

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, tail))
        {
            return false;
        }

        out->known = true;
        return true;
    }

    // The light of the chamber.
    if (strcmp(systemCommand, "ledctrl") == 0)
    {
        const char *mode = doc["system"]["led_mode"] | "";
        bool on = strcmp(mode, "on") == 0;

        char tail[48];
        snprintf(tail, sizeof(tail), "/chamber-light?on=%s", on ? "true" : "false");

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, tail))
        {
            return false;
        }

        out->known = true;
        return true;
    }

    // The filament of a slot is loaded.
    if (strcmp(printCommand, "ams_change_filament") == 0)
    {
        int target = doc["print"]["target"].as<int>();

        // The API of BambuBuddy knows the slots of the AMS: the numbers are
        // the ones of the slots of the units. The spool that is outside the
        // printer has a number of its own, and the API does not know it.
        if (target < 0 || target > 15)
        {
            return false;
        }

        char tail[48];
        snprintf(tail, sizeof(tail), "/ams/load?tray_id=%d", target);

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, tail))
        {
            return false;
        }

        out->known = true;
        return true;
    }

    // The filament of a slot is taken out.
    if (strcmp(printCommand, "unload_filament") == 0)
    {
        int target = doc["print"]["target"].as<int>();

        if (target < 0 || target > 15)
        {
            return false;
        }

        char tail[48];
        snprintf(tail, sizeof(tail), "/ams/unload?tray_id=%d", target);

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, tail))
        {
            return false;
        }

        out->known = true;
        return true;
    }

    return false;
}

#endif
