#ifndef _XLCD_MATERIALS_HPP
#define _XLCD_MATERIALS_HPP

// C++ side of the material library: turns remote catalogue payloads into
// library entries and keeps a cache on the filesystem so the picker still
// works when the network is down.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include "debug.h"
#include "materials.h"
#include "bambuddy_paths.hpp"
#include "filesystem.h"
#include "paths.h"
#include "http.hpp"

static inline void xtouch_materials_copy(char *destination, size_t size, const char *source)
{
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }
    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
}

// The color of a filament is normalized in the store, so every source of
// filaments (Bambuddy, the Bambu Cloud, the user) speaks the same color.

// Parses the "filaments" array of the Bambuddy inventory-filaments response.
// Each entry describes one filament type and colour in stock, with the
// filament id the printer knows it by.
static inline int xtouch_materials_parse_inventory(JsonArray filaments)
{
    int added = 0;

    for (JsonObject entry : filaments)
    {
        const char *type = entry["type"] | "";
        const char *color = entry["rgba"] | entry["color"] | "";
        const char *infoIdx = entry["tray_info_idx"] | "";
        const char *subtype = entry["subtype"] | "";
        const char *colorName = entry["color_name"] | "";

        if (type[0] == '\0')
        {
            continue;
        }

        char normalizedColor[XTOUCH_MATERIAL_COLOR_MAX];
        xtouch_materials_normalize_color(color, normalizedColor, sizeof(normalizedColor));

        // Name: "PLA" plus the subtype or the colour name, whichever is set.
        char name[XTOUCH_MATERIAL_NAME_MAX];
        if (subtype[0] != '\0')
        {
            snprintf(name, sizeof(name), "%s %s", type, subtype);
        }
        else if (colorName[0] != '\0')
        {
            snprintf(name, sizeof(name), "%s %s", type, colorName);
        }
        else
        {
            snprintf(name, sizeof(name), "%s", type);
        }

        int stock = entry["spool_count"] | 0;

        // Without a filament id the entry cannot be assigned to a slot, so it
        // falls back to the generic preset of the material.
        const XTouchMaterial *generic = xtouch_materials_generic_for_type(type);
        const char *id = (infoIdx[0] != '\0') ? infoIdx : (generic != NULL ? generic->id : "");
        if (id[0] == '\0')
        {
            continue;
        }

        int tempMin = generic != NULL ? generic->temp_min : 190;
        int tempMax = generic != NULL ? generic->temp_max : 240;

        if (xtouch_materials_add(id, type, name, normalizedColor, tempMin, tempMax, stock,
                                 XTOUCH_MATERIAL_SOURCE_REMOTE) >= 0)
        {
            added++;
        }
    }

    return added;
}

// Parses the spool list of the Bambuddy inventory. Spool entries carry the
// brand and the material, and sometimes the filament id of the spool.
static inline int xtouch_materials_parse_spools(JsonArray spools)
{
    int added = 0;

    for (JsonObject spool : spools)
    {
        const char *material = spool["material"] | spool["filament_type"] | "";
        const char *brand = spool["brand"] | "";
        const char *colorName = spool["color_name"] | spool["color"] | "";
        const char *infoIdx = spool["tray_info_idx"] | spool["filament_id"] | spool["slicer_filament"] | "";

        if (material[0] == '\0')
        {
            continue;
        }

        char name[XTOUCH_MATERIAL_NAME_MAX];
        if (brand[0] != '\0' && colorName[0] != '\0')
        {
            snprintf(name, sizeof(name), "%s %s %s", brand, material, colorName);
        }
        else if (brand[0] != '\0')
        {
            snprintf(name, sizeof(name), "%s %s", brand, material);
        }
        else
        {
            snprintf(name, sizeof(name), "%s", material);
        }

        const XTouchMaterial *generic = xtouch_materials_generic_for_type(material);
        const char *id = (infoIdx[0] != '\0') ? infoIdx : (generic != NULL ? generic->id : "");
        if (id[0] == '\0')
        {
            continue;
        }

        char color[XTOUCH_MATERIAL_COLOR_MAX];
        xtouch_materials_normalize_color(spool["rgba"] | spool["color_hex"] | "", color, sizeof(color));

        // What is left of the spool, in grams. BambuBuddy gives the weight
        // of the full spool and the weight that is already used of it.
        int stock = spool["remaining_grams"] | 0;

        if (stock == 0)
        {
            int full = spool["label_weight"] | 0;
            int used = spool["weight_used"] | 0;

            stock = full - used;

            if (stock < 0)
            {
                stock = 0;
            }
        }

        int tempMin = generic != NULL ? generic->temp_min : 190;
        int tempMax = generic != NULL ? generic->temp_max : 240;

        if (xtouch_materials_add(id, material, name, color, tempMin, tempMax, stock,
                                 XTOUCH_MATERIAL_SOURCE_REMOTE) >= 0)
        {
            added++;
        }
    }

    return added;
}

// Writes the remote entries to the filesystem so the picker keeps working
// without a network.
static inline void xtouch_materials_save_cache()
{
    DynamicJsonDocument doc(4096);
    JsonArray array = doc.createNestedArray("materials");

    for (int i = 0; i < xtouch_materials_count(); i++)
    {
        const XTouchMaterial *material = xtouch_materials_get(i);
        if (material->source == XTOUCH_MATERIAL_SOURCE_GENERIC)
        {
            continue;
        }

        JsonObject entry = array.createNestedObject();
        entry["id"] = material->id;
        entry["type"] = material->type;
        entry["name"] = material->name;
        entry["color"] = material->color;
        entry["temp_min"] = material->temp_min;
        entry["temp_max"] = material->temp_max;
        entry["stock"] = material->stock;
    }

    xtouch_filesystem_writeJson(LittleFS, xtouch_paths_materials, doc);
}

// Restores the remote entries from the filesystem.
static inline int xtouch_materials_load_cache()
{
    // A device that never had a remote source has no cache. The file is not
    // read then, so the log does not call a missing file an error.
    if (!xtouch_filesystem_exist(LittleFS, xtouch_paths_materials))
    {
        return 0;
    }

    DynamicJsonDocument doc(4096);
    doc = xtouch_filesystem_readJson(LittleFS, xtouch_paths_materials, false, 4096);

    JsonArray array = doc["materials"].as<JsonArray>();
    if (array.isNull())
    {
        return 0;
    }

    int loaded = 0;
    for (JsonObject entry : array)
    {
        const char *id = entry["id"] | "";
        if (id[0] == '\0')
        {
            continue;
        }

        if (xtouch_materials_add(id, entry["type"] | "", entry["name"] | "", entry["color"] | "FFFFFFFF",
                                 entry["temp_min"] | 190, entry["temp_max"] | 240, entry["stock"] | 0,
                                 XTOUCH_MATERIAL_SOURCE_REMOTE) >= 0)
        {
            loaded++;
        }
    }

    return loaded;
}

// Refreshes the library from a Bambuddy instance. The inventory endpoint
// answers with the filaments in stock, grouped by type and colour.
static inline int xtouch_materials_refresh_bambuddy(const char *baseUrl, const char *apiKey)
{
    if (baseUrl == NULL || baseUrl[0] == '\0')
    {
        return -1;
    }

    // The spools of the user are in the inventory of BambuBuddy.
    //
    // The address used to be "/api/v1/printers/inventory-filaments", which
    // is not an address of BambuBuddy: the answer was "422", because the
    // server took the last part of the address for the number of a printer.
    char url[256];

    if (!xtouch_bambuddy_spools_path(url, sizeof(url), baseUrl))
    {
        return -1;
    }

    String &body = xtouch_internet_body();
    int status = 0;
    if (!xtouch_http_bambuddy_get(url, apiKey, body, status))
    {
        ConsoleError.printf("[XTouch][Materials] Bambuddy inventory request failed: %d\n", status);
        return -1;
    }

    DynamicJsonDocument doc(4096);
    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Materials] Bambuddy inventory response is not valid JSON"));
        return -1;
    }

    // The answer is a list of spools. Some versions of BambuBuddy answer
    // with an object that holds the list inside, so both are read.
    JsonArray spools;
    JsonVariant root = doc.as<JsonVariant>();

    if (root.is<JsonArray>())
    {
        spools = root.as<JsonArray>();
    }
    else
    {
        spools = doc["spools"].as<JsonArray>();

        if (spools.isNull())
        {
            spools = doc["filaments"].as<JsonArray>();
        }
    }

    if (spools.isNull())
    {
        ConsoleError.println(F("[XTouch][Materials] Bambuddy inventory holds no spools"));
        return -1;
    }

    xtouch_materials_clear_remote();
    int added = xtouch_materials_parse_spools(spools);

    ConsoleInfo.printf("[XTouch][Materials] Bambuddy answered with %d spools\n",
                        (int)spools.size());

    if (added > 0)
    {
        xtouch_materials_save_cache();
    }

    ConsoleInfo.printf("[XTouch][Materials] %d materials from Bambuddy\n", added);
    return added;
}

#endif
