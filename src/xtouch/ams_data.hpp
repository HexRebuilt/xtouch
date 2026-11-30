#ifndef _XLCD_AMS_DATA
#define _XLCD_AMS_DATA

// C++ side of the AMS inventory: turns the AMS section of a printer status
// payload into the per-unit / per-tray model held in bambuStatus.
//
// Two payload shapes feed the same model:
//   * the printer's own push_status, where the AMS sits under
//     "print"."ams"."ams" and the external spool under "print"."vt_tray";
//   * a Bambuddy MQTT status, where "ams" and "vt_tray" sit at the root and
//     carry the same fields.
//
// This header is included from C++ translation units only (the C side of the
// AMS code lives in ams.h / ams.c and never sees ArduinoJson).

#include <Arduino.h>
#include <ArduinoJson.h>
#include <string.h>
#include "types.h"

// AMS payload fields are inconsistently typed between firmware revisions:
// some report numbers as JSON strings ("3"), others as real numbers.
static inline int xtouch_ams_json_int(JsonVariant value)
{
    if (value.is<String>())
    {
        return value.as<String>().toInt();
    }
    return value.as<int>();
}

static inline float xtouch_ams_json_float(JsonVariant value)
{
    if (value.is<String>())
    {
        return value.as<String>().toFloat();
    }
    return value.as<float>();
}

static inline void xtouch_ams_copy_string(char *destination, size_t size, JsonVariant value)
{
    const char *source = value | "";
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }
    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
}

// The physical presence mask of a unit, as a hexadecimal string ("e" means
// trays 1, 2 and 3 hold filament). Returns -1 when the unit reports no mask.
static inline int xtouch_ams_exist_bits(JsonVariant value)
{
    if (value.isNull())
    {
        return -1;
    }

    if (value.is<String>())
    {
        String text = value.as<String>();
        if (text.length() == 0)
        {
            return -1;
        }
        return (int)strtol(text.c_str(), NULL, 16);
    }

    return value.as<int>();
}

// Fills one tray from its JSON object.
static inline void xtouch_ams_parse_tray(JsonObject trayObject, XTouchAmsTray *tray, int existBits)
{
    tray->id = xtouch_ams_json_int(trayObject["id"]);
    tray->remain = xtouch_ams_json_int(trayObject["remain"]);
    tray->is_bbl = (trayObject["k"].is<int>() && trayObject["k"].as<int>() == 1);

    xtouch_ams_copy_string(tray->tray_type, sizeof(tray->tray_type), trayObject["tray_type"]);
    xtouch_ams_copy_string(tray->tray_color, sizeof(tray->tray_color), trayObject["tray_color"]);
    xtouch_ams_copy_string(tray->tray_info_idx, sizeof(tray->tray_info_idx), trayObject["tray_info_idx"]);

    tray->nozzle_temp_min = xtouch_ams_json_int(trayObject["nozzle_temp_min"]);
    tray->nozzle_temp_max = xtouch_ams_json_int(trayObject["nozzle_temp_max"]);

    // The presence mask is authoritative: a tray can carry the settings of a
    // material without a spool being in it.
    if (existBits >= 0)
    {
        int bit = (tray->id >= 0 && tray->id < 32) ? (1 << tray->id) : 0;
        tray->exist = (bit != 0) && ((existBits & bit) != 0);
    }
    else
    {
        tray->exist = (tray->tray_type[0] != '\0') || (tray->remain > 0);
    }
}

// Parses every AMS unit and its trays. Safe to call on every status update:
// the inventory is rebuilt from scratch each time.
static inline void xtouch_ams_parse_units(JsonArray units)
{
    memset(bambuStatus.ams_units, 0, sizeof(bambuStatus.ams_units));
    bambuStatus.ams_unit_count = 0;

    int unitIndex = 0;
    for (JsonObject unitObject : units)
    {
        if (unitIndex >= XTOUCH_AMS_MAX_UNITS)
        {
            break;
        }

        XTouchAmsUnit &unit = bambuStatus.ams_units[unitIndex];
        unit.id = xtouch_ams_json_int(unitObject["id"]);
        unit.exist = true;
        unit.humidity = xtouch_ams_json_int(unitObject["humidity"]);
        unit.temp = xtouch_ams_json_float(unitObject["temp"]);

        int existBits = xtouch_ams_exist_bits(unitObject["tray_exist_bits"]);

        int trayIndex = 0;
        JsonArray trays = unitObject["tray"].as<JsonArray>();
        for (JsonObject trayObject : trays)
        {
            if (trayIndex >= XTOUCH_AMS_MAX_TRAYS)
            {
                break;
            }

            xtouch_ams_parse_tray(trayObject, &unit.trays[trayIndex], existBits);
            trayIndex++;
        }

        unitIndex++;
    }

    bambuStatus.ams_unit_count = unitIndex;
}

// Parses the external spool(s). The printer reports a single object, a
// Bambuddy status an array; both are accepted.
static inline void xtouch_ams_parse_vt_tray(JsonVariant vtTray)
{
    memset(bambuStatus.vt_tray, 0, sizeof(bambuStatus.vt_tray));
    bambuStatus.vt_tray_count = 0;

    if (vtTray.isNull())
    {
        return;
    }

    if (vtTray.is<JsonObject>())
    {
        JsonObject trayObject = vtTray.as<JsonObject>();
        XTouchAmsTray *tray = &bambuStatus.vt_tray[0];
        xtouch_ams_parse_tray(trayObject, tray, -1);
        tray->exist = true;
        bambuStatus.vt_tray_count = 1;
        return;
    }

    if (vtTray.is<JsonArray>())
    {
        int index = 0;
        for (JsonObject trayObject : vtTray.as<JsonArray>())
        {
            if (index >= 2)
            {
                break;
            }
            xtouch_ams_parse_tray(trayObject, &bambuStatus.vt_tray[index], -1);
            bambuStatus.vt_tray[index].exist = true;
            index++;
        }
        bambuStatus.vt_tray_count = index;
    }
}

// Finds the AMS section in a status payload and fills the model. Works for the
// printer's push_status and for a Bambuddy status alike.
static inline void xtouch_ams_parse_status_payload(JsonVariant root)
{
    if (root.isNull())
    {
        return;
    }

    JsonVariant printSection = root["print"];
    bool hasPrintSection = !printSection.isNull();

    JsonVariant amsSection = hasPrintSection ? printSection["ams"] : root["ams"];
    if (!amsSection.isNull())
    {
        JsonArray units = amsSection["ams"].as<JsonArray>();
        if (!units.isNull())
        {
            xtouch_ams_parse_units(units);
        }
    }

    JsonVariant vtTray = hasPrintSection ? printSection["vt_tray"] : root["vt_tray"];
    if (!vtTray.isNull())
    {
        xtouch_ams_parse_vt_tray(vtTray);
    }
}

#endif
