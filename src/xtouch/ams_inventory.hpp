#ifndef _XLCD_AMS_INVENTORY
#define _XLCD_AMS_INVENTORY

// Helpers for the inventory of the AMS.
//
// The rules here do not need the chip, so they live in a header of their own
// and are checked by the native test. The model in types.h is the one place
// where the filament of a slot is kept, whether the answer came from MQTT or
// from the REST API of BambuBuddy.

#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#include "types.h"

// The family of status that reported an inventory.
//
// The printer's own status and the status of BambuBuddy share the model, but
// details from one family must not leak into the other when the source is
// changed. The two BambuBuddy transports share one family: their answers
// have the same shape and can fill each other's missing fields.
typedef enum
{
    XTOUCH_AMS_INVENTORY_KIND_UNKNOWN = 0,
    XTOUCH_AMS_INVENTORY_KIND_PRINTER = 1,
    XTOUCH_AMS_INVENTORY_KIND_BAMBU = 2,
} XTouchAmsInventoryKind;

// The fields a source can report for one slot.
#define XTOUCH_AMS_FIELD_TYPE (1u << 0)
#define XTOUCH_AMS_FIELD_COLOR (1u << 1)
#define XTOUCH_AMS_FIELD_INFO (1u << 2)
#define XTOUCH_AMS_FIELD_BRAND (1u << 3)
#define XTOUCH_AMS_FIELD_TEMP_MIN (1u << 4)
#define XTOUCH_AMS_FIELD_TEMP_MAX (1u << 5)
#define XTOUCH_AMS_FIELD_EXISTS (1u << 6)
#define XTOUCH_AMS_FIELD_REMAIN (1u << 7)

// True when the source reported the field.
static inline bool xtouch_ams_field_known(const XTouchAmsTray *tray, unsigned char field)
{
    return tray != NULL && (tray->known_fields & field) != 0;
}

// The name of the brand/profile of a slot.
//
// BambuBuddy calls it "tray_sub_brands". The id of the filament is the
// fallback: it is the profile the printer knows when the source does not
// give a name of its own.
static inline const char *xtouch_ams_profile_name(const XTouchAmsTray *tray)
{
    if (tray == NULL)
    {
        return NULL;
    }

    if (tray->tray_sub_brands[0] != '\0')
    {
        return tray->tray_sub_brands;
    }

    if (tray->tray_info_idx[0] != '\0')
    {
        return tray->tray_info_idx;
    }

    return NULL;
}

// True when a slot carries every piece of filament information the device
// can show.
//
// An empty value is not a value. A source that has no temperature range or
// no answer about the occupancy has not delivered the whole slot, even when
// it has delivered the kind and the colour of the material.
static inline bool xtouch_ams_tray_has_complete_details(const XTouchAmsTray *tray)
{
    if (tray == NULL)
    {
        return false;
    }

    bool hasType = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_TYPE) &&
                   tray->tray_type[0] != '\0';
    bool hasColour = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_COLOR) &&
                     strlen(tray->tray_color) >= 6;
    bool hasInfo = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_INFO) &&
                   tray->tray_info_idx[0] != '\0';
    bool hasProfile = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_BRAND) &&
                      tray->tray_sub_brands[0] != '\0';
    bool hasMinimum = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_TEMP_MIN) &&
                      tray->nozzle_temp_min > 0;
    bool hasMaximum = xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_TEMP_MAX) &&
                      tray->nozzle_temp_max > 0;

    return hasType && hasColour && hasInfo && hasProfile && hasMinimum && hasMaximum &&
           xtouch_ams_field_known(tray, XTOUCH_AMS_FIELD_EXISTS);
}

// True when the older answer has details that the current answer did not
// deliver.
static inline bool xtouch_ams_older_details_are_preferred(const XTouchAmsTray *older,
                                                           const XTouchAmsTray *current)
{
    if (older == NULL || current == NULL)
    {
        return false;
    }

    return older->inventory_kind == XTOUCH_AMS_INVENTORY_KIND_BAMBU &&
           current->inventory_kind == XTOUCH_AMS_INVENTORY_KIND_BAMBU &&
           !xtouch_ams_tray_has_complete_details(current);
}

static inline bool xtouch_ams_copy_text(char *destination, size_t size, const char *source)
{
    if (destination == NULL || size == 0 || source == NULL || source[0] == '\0')
    {
        return false;
    }

    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
    return true;
}

// Keeps the fields that the current answer did not deliver.
//
// The newest answer is the authority for every field it reports. An older
// answer from the same BambuBuddy family - often the REST answer - is used
// only to fill a field that the current answer left out. This lets an
// incomplete MQTT answer keep the REST details it cannot deliver, while a
// newer occupancy answer is never hidden by an older inventory.
//
// Returns true when at least one field was taken from the older answer.
static inline bool xtouch_ams_merge_missing_details(XTouchAmsTray *current,
                                                    const XTouchAmsTray *older)
{
    if (!xtouch_ams_older_details_are_preferred(older, current))
    {
        return false;
    }

    bool copied = false;
    unsigned char known = 0;

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_TYPE) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_TYPE) &&
        xtouch_ams_copy_text(current->tray_type, sizeof(current->tray_type), older->tray_type))
    {
        known |= XTOUCH_AMS_FIELD_TYPE;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_COLOR) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_COLOR) &&
        xtouch_ams_copy_text(current->tray_color, sizeof(current->tray_color), older->tray_color))
    {
        known |= XTOUCH_AMS_FIELD_COLOR;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_INFO) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_INFO) &&
        xtouch_ams_copy_text(current->tray_info_idx, sizeof(current->tray_info_idx), older->tray_info_idx))
    {
        known |= XTOUCH_AMS_FIELD_INFO;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_BRAND) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_BRAND) &&
        xtouch_ams_copy_text(current->tray_sub_brands, sizeof(current->tray_sub_brands), older->tray_sub_brands))
    {
        known |= XTOUCH_AMS_FIELD_BRAND;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_TEMP_MIN) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_TEMP_MIN) &&
        older->nozzle_temp_min > 0)
    {
        current->nozzle_temp_min = older->nozzle_temp_min;
        known |= XTOUCH_AMS_FIELD_TEMP_MIN;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_TEMP_MAX) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_TEMP_MAX) &&
        older->nozzle_temp_max > 0)
    {
        current->nozzle_temp_max = older->nozzle_temp_max;
        known |= XTOUCH_AMS_FIELD_TEMP_MAX;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_EXISTS) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_EXISTS))
    {
        current->exist = older->exist;
        known |= XTOUCH_AMS_FIELD_EXISTS;
        copied = true;
    }

    if (!xtouch_ams_field_known(current, XTOUCH_AMS_FIELD_REMAIN) &&
        xtouch_ams_field_known(older, XTOUCH_AMS_FIELD_REMAIN))
    {
        current->remain = older->remain;
        known |= XTOUCH_AMS_FIELD_REMAIN;
        copied = true;
    }

    if (copied)
    {
        current->known_fields |= known;
    }

    return copied;
}

#endif
