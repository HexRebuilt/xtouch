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
#define XTOUCH_BAMBUDDY_COMMAND_PATH 256

// The room of a value that goes into the address of a command.
#define XTOUCH_BAMBUDDY_COMMAND_VALUE 96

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

    // The name of the command, in the words of the user.
    //
    // The name is what the device says when the instance refuses the
    // command: a refusal that does not name the command is a refusal the
    // user cannot do anything about.
    char name[48];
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

// Writes a value into a room, escaped for an address.
//
// The value is written as it is when every character of it may go into an
// address as it is, and as the number of the character when it may not: the
// name of a filament has a space in it, and a space in an address is a
// space that the server refuses.
//
// Returns false when the value does not fit.
inline bool xtouch_bambuddy_command_escape(char *out, size_t outLen, const char *value)
{
    if (out == NULL || outLen == 0)
    {
        return false;
    }

    size_t used = 0;

    for (size_t i = 0; value != NULL && value[i] != '\0'; i++)
    {
        unsigned char character = (unsigned char)value[i];

        bool plain = (character >= 'a' && character <= 'z') ||
                     (character >= 'A' && character <= 'Z') ||
                     (character >= '0' && character <= '9') ||
                     character == '-' || character == '_' ||
                     character == '.' || character == '~';

        if (plain)
        {
            if (used + 2 > outLen)
            {
                return false;
            }

            out[used++] = (char)character;
            continue;
        }

        if (used + 4 > outLen)
        {
            return false;
        }

        snprintf(out + used, outLen - used, "%%%02X", character);
        used += 3;
    }

    out[used] = '\0';

    return true;
}

// Writes the colour of a filament into a room.
//
// The printer says the colour in six characters and the API of BambuBuddy
// wants it in eight: the two last ones are the opacity, and a filament that
// is not transparent is fully opaque.
//
// Returns false when the colour is not a colour.
inline bool xtouch_bambuddy_command_color(char *out, size_t outLen, const char *color)
{
    if (out == NULL || outLen < 9 || color == NULL)
    {
        return false;
    }

    size_t length = strlen(color);

    if (length == 6)
    {
        snprintf(out, outLen, "%sFF", color);
        return true;
    }

    if (length != 8)
    {
        return false;
    }

    return xtouch_bambuddy_command_escape(out, outLen, color);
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

        snprintf(out->name, sizeof(out->name), "the skip of the objects");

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

        snprintf(out->name, sizeof(out->name), "%s of the print",
                 strcmp(printCommand, "stop") == 0 ? "the stop" :
                 (strcmp(printCommand, "pause") == 0 ? "the hold" : "the going on"));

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

        snprintf(out->name, sizeof(out->name), "the speed of the print");

        out->known = true;
        return true;
    }

    // The filament of a slot is written.
    //
    // The API of BambuBuddy takes the filament of a slot as a question whose
    // values are in the address itself. The spool that is outside the printer
    // is not a slot of an AMS, and the API has no place for it: the command
    // is refused, and the user is told that it is refused.
    if (strcmp(printCommand, "ams_filament_setting") == 0)
    {
        int amsId = doc["print"]["ams_id"] | -1;
        int trayId = doc["print"]["tray_id"] | -1;

        if (amsId < 0 || amsId > 3 || trayId < 0 || trayId > 3)
        {
            return false;
        }

        char infoIdx[XTOUCH_BAMBUDDY_COMMAND_VALUE];
        char type[XTOUCH_BAMBUDDY_COMMAND_VALUE];
        char color[XTOUCH_BAMBUDDY_COMMAND_VALUE];
        char brands[XTOUCH_BAMBUDDY_COMMAND_VALUE];
        char setting[XTOUCH_BAMBUDDY_COMMAND_VALUE];

        if (!xtouch_bambuddy_command_escape(infoIdx, sizeof(infoIdx),
                                            doc["print"]["tray_info_idx"] | "") ||
            !xtouch_bambuddy_command_escape(type, sizeof(type),
                                            doc["print"]["tray_type"] | "") ||
            !xtouch_bambuddy_command_color(color, sizeof(color),
                                           doc["print"]["tray_color"] | "") ||
            !xtouch_bambuddy_command_escape(brands, sizeof(brands),
                                            doc["print"]["tray_id_name"] | "") ||
            !xtouch_bambuddy_command_escape(setting, sizeof(setting),
                                            doc["print"]["setting_id"] | ""))
        {
            return false;
        }

        char tail[XTOUCH_BAMBUDDY_COMMAND_PATH];

        int written = snprintf(tail, sizeof(tail),
                               "/slots/%d/%d/configure"
                               "?tray_info_idx=%s&tray_type=%s&tray_sub_brands=%s"
                               "&tray_color=%s&nozzle_temp_min=%d&nozzle_temp_max=%d"
                               "&setting_id=%s",
                               amsId, trayId, infoIdx, type, brands, color,
                               doc["print"]["nozzle_temp_min"] | 0,
                               doc["print"]["nozzle_temp_max"] | 0,
                               setting);

        if (written <= 0 || (size_t)written >= sizeof(tail))
        {
            return false;
        }

        if (!xtouch_bambuddy_command_path(out->path, sizeof(out->path), printerId, tail))
        {
            return false;
        }

        snprintf(out->name, sizeof(out->name), "the filament of the slot");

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

        snprintf(out->name, sizeof(out->name), "the light of the chamber");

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

        snprintf(out->name, sizeof(out->name), "the loading of the filament");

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

        snprintf(out->name, sizeof(out->name), "the taking out of the filament");

        out->known = true;
        return true;
    }

    return false;
}

#endif
