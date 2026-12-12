#ifndef _XLCD_MATERIALS
#define _XLCD_MATERIALS

// Material library for the AMS / external spool editor.
//
// The library is the list of filaments the user can assign to a slot. It has
// two tiers:
//
//   1. The catalogue of the firmware: the list of Bambu in OrcaSlicer, with
//      every kind of filament, every colour it comes in, the id the printer
//      knows it by and the temperatures it is printed at. It is in the flash
//      of the chip and is read one filament at a time (materials_catalogue.h).
//   2. The store of the device: the spools of the user, from Bambuddy or the
//      Bambu Cloud, and the materials the user typed in on the device.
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
    XTOUCH_MATERIAL_SOURCE_CATALOGUE = 3,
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

// Empties the store of the device. Safe to call twice.
void xtouch_materials_init(void);

int xtouch_materials_count(void);
const XTouchMaterial *xtouch_materials_get(int index);
const XTouchMaterial *xtouch_materials_find_by_id(const char *id);
int xtouch_materials_find_index_by_id(const char *id);

// The generic preset for a material type, used to pre-fill a manual entry.
// It comes from the catalogue of the firmware. The answer is in the memory of
// the device and is good until the next question.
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

// Drops every remote entry, keeping the materials the user typed in.
void xtouch_materials_clear_remote(void);

// Pulls the catalogue from the configured remote source. Returns the number of
// materials added, or a negative value when the source is not configured or
// unreachable.
int xtouch_materials_refresh_remote(void);

// Asks the source for the list of the spools and fills the library of the
// materials with them. The address and the key are the ones of the question.
//
// The fetch does **not** change the settings of the device: the settings are
// written by the save of the page of the setup. Returns the number of
// materials added, or a negative value when the source is not there or did
// not answer.
int xtouch_materials_fetch_spools(const char *url, const char *key);

#ifdef __cplusplus
} /*extern "C"*/
#endif

#endif
