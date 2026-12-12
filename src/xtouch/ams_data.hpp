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

#include <ArduinoJson.h>
#include <stdlib.h>
#include <string.h>
#include "types.h"

// The C side owns the tray that feeds the print.
extern "C" void xtouch_ams_parse_tray_now(int tray_now);

// AMS payload fields are inconsistently typed between firmware revisions:
// some report numbers as JSON strings ("3"), others as real numbers. The
// string is read straight from the document, so no copy is made.
static inline int xtouch_ams_json_int(JsonVariant value)
{
    if (value.is<const char *>())
    {
        return atoi(value.as<const char *>());
    }
    return value.as<int>();
}

static inline float xtouch_ams_json_float(JsonVariant value)
{
    if (value.is<const char *>())
    {
        return (float)atof(value.as<const char *>());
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

// The presence mask of a unit, as a hexadecimal string ("e" means trays 1, 2
// and 3 hold filament). Returns -1 when the unit reports no mask.
static inline int xtouch_ams_exist_bits(JsonVariant value)
{
    if (value.isNull())
    {
        return -1;
    }

    if (value.is<const char *>())
    {
        const char *text = value.as<const char *>();
        if (text == NULL || text[0] == '\0')
        {
            return -1;
        }
        return (int)strtol(text, NULL, 16);
    }

    return value.as<int>();
}

// The bit a slot occupies in the global "tray_exist_bits" mask.
//
// The layout is the one Bambu Studio and Bambuddy use:
//   * a regular AMS numbers its four slots after the unit: "ams_id * 4 + slot";
//   * an AMS-HT (unit id 128 and up) is a single-tray dry box whose bit sits
//     at "16 + (ams_id - 128)", one consecutive bit per unit;
//   * a rack AMS (unit 32) starts at global tray 28.
//
// Returns -1 for a unit whose layout is unknown, so the caller falls back to
// what the payload itself says.
static inline int xtouch_ams_tray_flag_bit(int amsId, int trayId)
{
    if (amsId >= 128 && amsId <= 135)
    {
        return 16 + (amsId - 128);
    }

    if (amsId == 32)
    {
        return 28 + trayId;
    }

    // The AMS Lite of the A2L reports the physical unit id 16 but its masks
    // sit at the position of unit 6, so it is folded to that id here.
    if (amsId == 16)
    {
        amsId = 6;
    }

    if (amsId >= 0 && amsId <= 7 && trayId >= 0 && trayId < XTOUCH_AMS_MAX_TRAYS)
    {
        return amsId * XTOUCH_AMS_MAX_TRAYS + trayId;
    }

    return -1;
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
        int bit = xtouch_ams_tray_flag_bit(tray->ams_id, tray->id);
        if (bit >= 0)
        {
            tray->exist = ((existBits & (1 << bit)) != 0);
            return;
        }
    }

    // The instance of BambuBuddy has no mask of the slots, but it says for
    // every slot whether a spool is in it. That answer is the authority when
    // it is there: a slot can carry the settings of a material without a
    // spool being in it.
    if (trayObject.containsKey("exists"))
    {
        tray->exist = trayObject["exists"].as<bool>();
        return;
    }

    tray->exist = (tray->tray_type[0] != '\0') || (tray->remain > 0);
}

// Parses every AMS unit and its trays. Safe to call on every status update:
// the inventory is rebuilt from scratch each time.
//
// existBits is the global "tray_exist_bits" mask, which covers every unit.
static inline void xtouch_ams_parse_units(JsonArray units, int existBits)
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

        int trayIndex = 0;
        JsonArray trays = unitObject["tray"].as<JsonArray>();
        for (JsonObject trayObject : trays)
        {
            if (trayIndex >= XTOUCH_AMS_MAX_TRAYS)
            {
                break;
            }

            XTouchAmsTray tray;
            memset(&tray, 0, sizeof(tray));
            tray.ams_id = unit.id;
            xtouch_ams_parse_tray(trayObject, &tray, existBits);

            // The trays are placed by their own id, so a payload that leaves
            // out an empty slot still lands on the right one.
            int target = trayIndex;
            if (trayObject.containsKey("id"))
            {
                int id = xtouch_ams_json_int(trayObject["id"]);
                if (id >= 0 && id < XTOUCH_AMS_MAX_TRAYS)
                {
                    target = id;
                }
            }

            unit.trays[target] = tray;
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
        tray->ams_id = tray->id;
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
            bambuStatus.vt_tray[index].ams_id = bambuStatus.vt_tray[index].id;
            index++;
        }
        bambuStatus.vt_tray_count = index;
    }
}

// The tray that feeds the print, read from a JSON value that may be a number
// or a string.
static inline void xtouch_ams_parse_tray_now_json(JsonVariant value)
{
    if (value.isNull())
    {
        return;
    }

    xtouch_ams_parse_tray_now(xtouch_ams_json_int(value));
}

// Finds the AMS section in a status payload and fills the model. Works for the
// printer's push_status and for a Bambuddy status alike.
//
// The two shapes differ in where the pieces sit:
//   * the printer keeps the units under "print"."ams"."ams", the external
//     spool under "print"."vt_tray" and the masks under "ams";
//   * a Bambuddy status carries "ams" and "vt_tray" at its root.
static inline void xtouch_ams_parse_status_payload(JsonVariant root)
{
    if (root.isNull())
    {
        return;
    }

    JsonVariant printSection = root["print"];
    bool hasPrintSection = !printSection.isNull();

    JsonVariant amsSection = hasPrintSection ? printSection["ams"] : root["ams"];

    // The presence mask covers every unit, so it is read before the units.
    int existBits = -1;
    if (hasPrintSection)
    {
        existBits = xtouch_ams_exist_bits(root["ams"]["tray_exist_bits"]);
    }
    else
    {
        existBits = xtouch_ams_exist_bits(root["tray_exist_bits"]);
    }

    if (!amsSection.isNull())
    {
        // The printer nests the units one level deeper than Bambuddy.
        JsonArray units = amsSection.is<JsonArray>() ? amsSection.as<JsonArray>()
                                                     : amsSection["ams"].as<JsonArray>();
        if (!units.isNull())
        {
            xtouch_ams_parse_units(units, existBits);
        }
    }

    JsonVariant vtTray = hasPrintSection ? printSection["vt_tray"] : root["vt_tray"];
    if (!vtTray.isNull())
    {
        xtouch_ams_parse_vt_tray(vtTray);
    }
}

#endif
