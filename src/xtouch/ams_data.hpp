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
#include "ams_inventory.hpp"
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
static inline void xtouch_ams_parse_tray(JsonObject trayObject, XTouchAmsTray *tray,
                                        int existBits, XTouchAmsInventoryKind kind)
{
    tray->id = xtouch_ams_json_int(trayObject["id"]);
    tray->inventory_kind = (unsigned char)kind;

    if (trayObject.containsKey("remain"))
    {
        tray->remain = xtouch_ams_json_int(trayObject["remain"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_REMAIN;
    }

    tray->is_bbl = (trayObject["k"].is<int>() && trayObject["k"].as<int>() == 1);

    if (trayObject.containsKey("tray_type"))
    {
        xtouch_ams_copy_string(tray->tray_type, sizeof(tray->tray_type), trayObject["tray_type"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_TYPE;
    }

    if (trayObject.containsKey("tray_color"))
    {
        xtouch_ams_copy_string(tray->tray_color, sizeof(tray->tray_color), trayObject["tray_color"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_COLOR;
    }

    if (trayObject.containsKey("tray_info_idx"))
    {
        xtouch_ams_copy_string(tray->tray_info_idx, sizeof(tray->tray_info_idx), trayObject["tray_info_idx"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_INFO;
    }

    // BambuBuddy calls the brand/profile "tray_sub_brands". The printer's
    // own command calls the same name "tray_id_name".
    if (trayObject.containsKey("tray_sub_brands"))
    {
        xtouch_ams_copy_string(tray->tray_sub_brands, sizeof(tray->tray_sub_brands),
                               trayObject["tray_sub_brands"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_BRAND;
    }
    else if (trayObject.containsKey("tray_id_name"))
    {
        xtouch_ams_copy_string(tray->tray_sub_brands, sizeof(tray->tray_sub_brands),
                               trayObject["tray_id_name"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_BRAND;
    }

    if (trayObject.containsKey("nozzle_temp_min"))
    {
        tray->nozzle_temp_min = xtouch_ams_json_int(trayObject["nozzle_temp_min"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_TEMP_MIN;
    }

    if (trayObject.containsKey("nozzle_temp_max"))
    {
        tray->nozzle_temp_max = xtouch_ams_json_int(trayObject["nozzle_temp_max"]);
        tray->known_fields |= XTOUCH_AMS_FIELD_TEMP_MAX;
    }

    // The per-slot answer of BambuBuddy is the most direct answer about the
    // occupancy, so it wins over the global mask when both are present.
    if (trayObject.containsKey("exists"))
    {
        tray->exist = trayObject["exists"].as<bool>();
        tray->known_fields |= XTOUCH_AMS_FIELD_EXISTS;
        return;
    }

    // The presence mask is authoritative for the printer's own status: a
    // tray can carry the settings of a material without a spool being in it.
    if (existBits >= 0)
    {
        int bit = xtouch_ams_tray_flag_bit(tray->ams_id, tray->id);
        if (bit >= 0)
        {
            tray->exist = ((existBits & (1 << bit)) != 0);
            tray->known_fields |= XTOUCH_AMS_FIELD_EXISTS;
            return;
        }
    }

    // Older MQTT answers have neither. The old fallback keeps their screen
    // working, but the occupancy is not marked as known: the UI can tell an
    // old answer from an explicit one.
    tray->exist = (tray->tray_type[0] != '\0') || (tray->remain > 0);
}

// Parses every AMS unit and its trays. Safe to call on every status update:
// the inventory is rebuilt from scratch each time.
//
// existBits is the global "tray_exist_bits" mask, which covers every unit.
//
// When a newer BambuBuddy answer follows an older one, the fields that the
// newer answer could not deliver are kept from the older answer. The previous
// unit is copied before it is replaced, so no second copy of the whole
// inventory is needed on the chip.
static inline void xtouch_ams_parse_units_from(JsonArray units, int existBits,
                                                XTouchAmsInventoryKind kind)
{
    int previousUnitCount = bambuStatus.ams_unit_count;
    int unitIndex = 0;

    for (JsonObject unitObject : units)
    {
        if (unitIndex >= XTOUCH_AMS_MAX_UNITS)
        {
            break;
        }

        XTouchAmsUnit previousUnit;
        bool hadPrevious = unitIndex < previousUnitCount;

        if (hadPrevious)
        {
            previousUnit = bambuStatus.ams_units[unitIndex];
        }

        XTouchAmsUnit &unit = bambuStatus.ams_units[unitIndex];
        memset(&unit, 0, sizeof(unit));

        unit.id = xtouch_ams_json_int(unitObject["id"]);

        // The details of an older answer belong to the unit with the same
        // id. A unit that changed its place in the answer must not receive
        // the details of another unit, and an answer without an id cannot
        // prove that it names the same unit.
        hadPrevious = hadPrevious && unitObject.containsKey("id") &&
                      previousUnit.id == unit.id;
        unit.exist = true;
        unit.humidity = xtouch_ams_json_int(unitObject["humidity"]);
        unit.temp = xtouch_ams_json_float(unitObject["temp"]);

        int trayIndex = 0;
        unsigned int parsedTrays = 0;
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
            xtouch_ams_parse_tray(trayObject, &tray, existBits, kind);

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

            if (hadPrevious && trayObject.containsKey("id") &&
                previousUnit.trays[target].id == tray.id)
            {
                xtouch_ams_merge_missing_details(&tray, &previousUnit.trays[target]);
            }

            unit.trays[target] = tray;
            parsedTrays |= (1u << target);
            trayIndex++;
        }

        // A newer BambuBuddy answer can leave a slot out. The older details
        // of that slot are kept until an answer names the slot again. An
        // empty array is different: it says that the unit has no slots, so
        // nothing is kept.
        if (hadPrevious && kind == XTOUCH_AMS_INVENTORY_KIND_BAMBU &&
            trays.size() > 0)
        {
            for (int target = 0; target < XTOUCH_AMS_MAX_TRAYS; target++)
            {
                if ((parsedTrays & (1u << target)) == 0 &&
                    previousUnit.trays[target].inventory_kind ==
                        XTOUCH_AMS_INVENTORY_KIND_BAMBU &&
                    previousUnit.trays[target].known_fields != 0)
                {
                    unit.trays[target] = previousUnit.trays[target];
                }
            }
        }

        unitIndex++;
    }

    // Units outside the new answer are cleared.
    for (int index = unitIndex; index < XTOUCH_AMS_MAX_UNITS; index++)
    {
        memset(&bambuStatus.ams_units[index], 0, sizeof(bambuStatus.ams_units[index]));
    }

    bambuStatus.ams_unit_count = unitIndex;
}

// Parses the units of the printer's own status.
static inline void xtouch_ams_parse_units(JsonArray units, int existBits)
{
    xtouch_ams_parse_units_from(units, existBits, XTOUCH_AMS_INVENTORY_KIND_PRINTER);
}

// Parses the external spool(s). The printer reports a single object, a
// Bambuddy status an array; both are accepted.
static inline void xtouch_ams_parse_vt_tray_from(JsonVariant vtTray,
                                                  XTouchAmsInventoryKind kind)
{
    XTouchAmsTray previous[2];
    memcpy(previous, bambuStatus.vt_tray, sizeof(previous));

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
        xtouch_ams_parse_tray(trayObject, tray, -1, kind);
        if (trayObject.containsKey("id") && previous[0].id == tray->id)
        {
            xtouch_ams_merge_missing_details(tray, &previous[0]);
        }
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
            xtouch_ams_parse_tray(trayObject, &bambuStatus.vt_tray[index], -1, kind);
            if (trayObject.containsKey("id") &&
                previous[index].id == bambuStatus.vt_tray[index].id)
            {
                xtouch_ams_merge_missing_details(&bambuStatus.vt_tray[index], &previous[index]);
            }
            bambuStatus.vt_tray[index].ams_id = bambuStatus.vt_tray[index].id;
            index++;
        }
        bambuStatus.vt_tray_count = index;
    }
}

// Parses the external spool of the printer's own status.
static inline void xtouch_ams_parse_vt_tray(JsonVariant vtTray)
{
    xtouch_ams_parse_vt_tray_from(vtTray, XTOUCH_AMS_INVENTORY_KIND_PRINTER);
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
    XTouchAmsInventoryKind kind = hasPrintSection
                                      ? XTOUCH_AMS_INVENTORY_KIND_PRINTER
                                      : XTOUCH_AMS_INVENTORY_KIND_BAMBU;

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
            xtouch_ams_parse_units_from(units, existBits, kind);
        }
    }

    JsonVariant vtTray = hasPrintSection ? printSection["vt_tray"] : root["vt_tray"];
    if (!vtTray.isNull())
    {
        xtouch_ams_parse_vt_tray_from(vtTray, kind);
    }
}

#endif
