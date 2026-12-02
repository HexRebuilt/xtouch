#ifndef _XLCD_MATERIALS
#define _XLCD_MATERIALS

// Material library for the AMS / external spool editor.
//
// The library is the list of filaments the user can assign to a slot. It has
// three tiers, all sharing this one store:
//
//   1. Generic presets (built into the firmware, always available offline).
//      One per material, using the generic Bambu filament id the printer
//      itself understands (PLA -> GFL99, PETG -> GFG99, ...).
//   2. Remote entries (Bambuddy inventory / Bambu Cloud catalogue), carrying
//      the real filament id, brand and colour of the spools the user owns.
//   3. Manual entries the user typed in on the device.
//
// The store is plain C so the UI (C) and the transport layer (C++) can both
// reach it. JSON parsing and caching live in materials.hpp.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

#define XTOUCH_MATERIAL_MAX 64
#define XTOUCH_MATERIAL_ID_MAX 12
#define XTOUCH_MATERIAL_TYPE_MAX 12
#define XTOUCH_MATERIAL_NAME_MAX 28
#define XTOUCH_MATERIAL_COLOR_MAX 10

enum XTouchMaterialSource
{
    XTOUCH_MATERIAL_SOURCE_GENERIC = 0,
    XTOUCH_MATERIAL_SOURCE_REMOTE = 1,
    XTOUCH_MATERIAL_SOURCE_CUSTOM = 2,
};

typedef struct XTouchMaterialStruct
{
    char id[XTOUCH_MATERIAL_ID_MAX];   // tray_info_idx, e.g. "GFL99"
    char type[XTOUCH_MATERIAL_TYPE_MAX]; // material, e.g. "PLA"
    char name[XTOUCH_MATERIAL_NAME_MAX]; // display name, e.g. "PLA Silk"
    char color[XTOUCH_MATERIAL_COLOR_MAX]; // "RRGGBBAA"
    int temp_min;
    int temp_max;
    int stock;    // spools known to be in stock, 0 when unknown
    uint8_t source;
} XTouchMaterial;

// Fills the store with the built-in generic presets. Safe to call twice.
void xtouch_materials_init(void);

int xtouch_materials_count(void);
const XTouchMaterial *xtouch_materials_get(int index);
const XTouchMaterial *xtouch_materials_find_by_id(const char *id);
int xtouch_materials_find_index_by_id(const char *id);

// The generic preset for a material type, used to pre-fill a manual entry.
const XTouchMaterial *xtouch_materials_generic_for_type(const char *type);

// Normalizes "#RRGGBB", "RRGGBB" or "RRGGBBAA" into the "RRGGBBAA" form the
// printer expects. An empty text becomes white.
void xtouch_materials_normalize_color(const char *input, char *output, size_t size);

// Adds or updates an entry. Returns the index of the entry, or -1 when the
// library is full and the id is new.
int xtouch_materials_add(const char *id, const char *type, const char *name, const char *color,
                         int temp_min, int temp_max, int stock, uint8_t source);

// Changes the temperatures of an entry that is already in the library. The
// entry keeps its color and its stock. Returns false when there is no entry
// with that id.
bool xtouch_materials_update_temps(const char *id, int temp_min, int temp_max);

// Drops every remote entry, keeping the generic presets.
void xtouch_materials_clear_remote(void);

// Pulls the catalogue from the configured remote source. Returns the number of
// materials added, or a negative value when the source is not configured or
// unreachable.
int xtouch_materials_refresh_remote(void);

// Stores the address and the key of the remote source and persists them.
void xtouch_materials_set_source(const char *url, const char *key);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
