#include "../ui.h"
#include "ui_comp_amseditor.h"
#include "xtouch/materials.h"
#include "xtouch/datasource.h"
#include "xtouch/cloud.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// AMS slot browser and filament editor.
//
// Four views share one overlay:
//
//   MANAGER  every AMS unit with its trays, plus the external spool
//   SLOT     the filament of one slot, with load / clear actions
//   PICKER   the material library, filtered by material type
//   CUSTOM   a hand written material (type, colour, temperatures, id)
//
// Applying a material publishes an "ams_filament_setting" command. The
// printer answers with the new slot contents on the next status update, so
// the manager shows what the printer really holds, not what was requested.

#define UI_AMS_BG 0x1c1c1e
#define UI_AMS_CARD_BG 0x2c2c2e
#define UI_AMS_TILE_BG 0x3a3a3c
#define UI_AMS_BUTTON_BG 0x48484a
#define UI_AMS_ACCENT 0x0a84ff
#define UI_AMS_TEXT 0xffffff
#define UI_AMS_MUTED 0x8e8e93
#define UI_AMS_WARNING 0xff453a

#define UI_AMS_PICKER_ROWS 6
#define UI_AMS_PICKER_PAGE_SIZE UI_AMS_PICKER_ROWS

typedef enum
{
    UI_AMS_VIEW_MANAGER = 0,
    UI_AMS_VIEW_SLOT,
    UI_AMS_VIEW_PICKER,
    UI_AMS_VIEW_CUSTOM,
    UI_AMS_VIEW_SOURCE,
    UI_AMS_VIEW_STATUS,
} ui_ams_view_t;

static lv_obj_t *ui_amsOverlay = NULL;
static lv_obj_t *ui_amsContent = NULL;
static lv_obj_t *ui_amsKeyboard = NULL;
static lv_obj_t *ui_amsUrlInput = NULL;
static lv_obj_t *ui_amsKeyInput = NULL;

static ui_ams_view_t ui_amsView = UI_AMS_VIEW_MANAGER;

// Slot under edit. ui_amsUnit is an index into bambuStatus.ams_units,
// ui_amsTray an index into that unit's trays. The external spool is
// addressed with ui_amsUnit = -1.
static int ui_amsUnit = 0;
static int ui_amsTray = 0;

static int ui_amsFilter = -1;
static int ui_amsPage = 0;
static int ui_amsManagerPage = 0;

// Material library filter types, rebuilt whenever the picker opens. They are
// copies, because the library store may change underneath them.
static char ui_amsFilterTypes[12][XTOUCH_MATERIAL_TYPE_MAX];
static int ui_amsFilterTypeCount = 0;

// Form state of the custom material.
static char ui_amsFormType[XTOUCH_MATERIAL_TYPE_MAX];
static char ui_amsFormName[XTOUCH_MATERIAL_NAME_MAX];
static char ui_amsFormColor[XTOUCH_MATERIAL_COLOR_MAX];
static char ui_amsFormId[XTOUCH_MATERIAL_ID_MAX];
static int ui_amsFormTempMin = 190;
static int ui_amsFormTempMax = 240;

static const char *ui_ams_material_types[] = {
    "PLA", "PETG", "ABS", "ASA", "TPU", "PA", "PC", "PLA-CF",
    "PETG-CF", "PA-CF", "PCTG", "PVA", "HIPS", "PE", "PP", "NYLON",
};
#define UI_AMS_MATERIAL_TYPE_COUNT (sizeof(ui_ams_material_types) / sizeof(ui_ams_material_types[0]))

static const char *ui_ams_colors[] = {
    "FFFFFFFF", "000000FF", "8E8E93FF", "FF453AFF", "FF9F0AFF", "FFD60AFF",
    "32D74BFF", "40C8E0FF", "0A84FFFF", "BF5AF2FF", "FF375FFF", "AC8E68FF",
};
#define UI_AMS_COLOR_COUNT (sizeof(ui_ams_colors) / sizeof(ui_ams_colors[0]))

static void ui_amsEditor_buildManager(lv_obj_t *parent);
static void ui_amsEditor_buildSlot(lv_obj_t *parent);
static void ui_amsEditor_buildPicker(lv_obj_t *parent);
static void ui_amsEditor_buildCustom(lv_obj_t *parent);
static void ui_amsEditor_buildSource(lv_obj_t *parent);
static void ui_amsEditor_buildStatus(lv_obj_t *parent);
static void ui_amsEditor_rebuild(void);

static lv_color_t ui_ams_color_from_hex(const char *hex)
{
    char buffer[7];
    if (hex == NULL)
    {
        return lv_color_hex(0x8e8e93);
    }

    strncpy(buffer, hex, 6);
    buffer[6] = '\0';
    return lv_color_hex(strtoul(buffer, NULL, 16));
}

static void ui_amsEditor_copy(char *destination, size_t size, const char *source)
{
    if (source == NULL)
    {
        destination[0] = '\0';
        return;
    }
    strncpy(destination, source, size - 1);
    destination[size - 1] = '\0';
}

// The printer unit id of the slot under edit. The external spool uses the
// reserved id 255.
static int ui_amsEditor_target_ams_id(void)
{
    if (ui_amsUnit < 0)
    {
        return XTOUCH_AMS_EXTERNAL_MAIN_ID;
    }

    if (ui_amsUnit < bambuStatus.ams_unit_count)
    {
        int id = bambuStatus.ams_units[ui_amsUnit].id;
        if (id >= 0)
        {
            return id;
        }
    }
    return ui_amsUnit;
}

// The tray currently under edit, or NULL when the external spool is selected.
static XTouchAmsTray *ui_amsEditor_current_tray(void)
{
    if (ui_amsUnit < 0)
    {
        if (bambuStatus.vt_tray_count > 0)
        {
            return &bambuStatus.vt_tray[0];
        }
        return NULL;
    }

    if (ui_amsUnit >= bambuStatus.ams_unit_count)
    {
        return NULL;
    }

    XTouchAmsUnit *unit = &bambuStatus.ams_units[ui_amsUnit];
    if (ui_amsTray < 0 || ui_amsTray >= XTOUCH_AMS_MAX_TRAYS)
    {
        return NULL;
    }
    return &unit->trays[ui_amsTray];
}

static lv_obj_t *ui_amsEditor_createCard(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, width, height);
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_AMS_CARD_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(card, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(card, 6, LV_PART_MAIN);
    lv_obj_set_style_pad_all(card, 4, LV_PART_MAIN);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

static lv_obj_t *ui_amsEditor_createButton(lv_obj_t *parent, const char *text, lv_coord_t width, lv_coord_t height, lv_event_cb_t callback, void *userData)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_set_size(button, width, height);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_AMS_BUTTON_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(button, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(button, 2, LV_PART_MAIN);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_center(label);

    if (callback != NULL)
    {
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, userData);
    }

    return button;
}

static lv_obj_t *ui_amsEditor_createLabel(lv_obj_t *parent, const char *text, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_14, LV_PART_MAIN);
    return label;
}

// ---------------------------------------------------------------------------
// actions

static void ui_amsEditor_onCloseClicked(lv_event_t *e)
{
    ui_amsEditor_close();
}

static void ui_amsEditor_onSlotClicked(lv_event_t *e)
{
    uintptr_t slot = (uintptr_t)lv_event_get_user_data(e);

    // The unit is stored as index + 1, so 0 marks the external spool.
    ui_amsUnit = (int)(slot >> 8) - 1;
    ui_amsTray = (int)(slot & 0xff);

    ui_amsView = UI_AMS_VIEW_SLOT;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_apply_material(const XTouchMaterial *material)
{
    if (material == NULL)
    {
        return;
    }

    XTouchAmsFilamentSetting *setting = &xTouchAmsFilamentSetting;

    setting->ams_id = ui_amsEditor_target_ams_id();
    setting->slot_id = (ui_amsUnit < 0) ? 0 : ui_amsTray;
    setting->nozzle_temp_min = material->temp_min;
    setting->nozzle_temp_max = material->temp_max;

    ui_amsEditor_copy(setting->tray_info_idx, sizeof(setting->tray_info_idx), material->id);
    ui_amsEditor_copy(setting->tray_type, sizeof(setting->tray_type), material->type);
    ui_amsEditor_copy(setting->tray_color, sizeof(setting->tray_color), material->color);
    ui_amsEditor_copy(setting->tray_id_name, sizeof(setting->tray_id_name), material->name);
    setting->setting_id[0] = '\0';

    lv_msg_send(XTOUCH_COMMAND_AMS_SET_FILAMENT, NULL);

    ui_amsView = UI_AMS_VIEW_SLOT;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onMaterialClicked(lv_event_t *e)
{
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    const XTouchMaterial *material = xtouch_materials_get((int)index);
    ui_amsEditor_apply_material(material);
}

static void ui_amsEditor_onChooseClicked(lv_event_t *e)
{
    ui_amsView = UI_AMS_VIEW_PICKER;
    ui_amsPage = 0;
    ui_amsFilter = -1;
    ui_amsFilterTypeCount = 0;

    for (int i = 0; i < xtouch_materials_count() && ui_amsFilterTypeCount < 12; i++)
    {
        const XTouchMaterial *material = xtouch_materials_get(i);
        bool known = false;
        for (int f = 0; f < ui_amsFilterTypeCount; f++)
        {
            if (strcmp(ui_amsFilterTypes[f], material->type) == 0)
            {
                known = true;
                break;
            }
        }
        if (!known)
        {
            ui_amsEditor_copy(ui_amsFilterTypes[ui_amsFilterTypeCount], XTOUCH_MATERIAL_TYPE_MAX, material->type);
            ui_amsFilterTypeCount++;
        }
    }

    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onLoadClicked(lv_event_t *e)
{
    xTouchAmsSlotTarget.ams_id = ui_amsEditor_target_ams_id();
    xTouchAmsSlotTarget.slot_id = (ui_amsUnit < 0) ? 0 : ui_amsTray;
    lv_msg_send(XTOUCH_COMMAND_AMS_LOAD_SLOT, NULL);
}

static void ui_amsEditor_onClearClicked(lv_event_t *e)
{
    XTouchAmsFilamentSetting *setting = &xTouchAmsFilamentSetting;

    setting->ams_id = ui_amsEditor_target_ams_id();
    setting->slot_id = (ui_amsUnit < 0) ? 0 : ui_amsTray;
    setting->nozzle_temp_min = 0;
    setting->nozzle_temp_max = 0;

    // "no_filament" is what the printer expects for an emptied slot.
    ui_amsEditor_copy(setting->tray_info_idx, sizeof(setting->tray_info_idx), "no_filament");
    ui_amsEditor_copy(setting->tray_type, sizeof(setting->tray_type), "");
    ui_amsEditor_copy(setting->tray_color, sizeof(setting->tray_color), "FFFFFF00");
    ui_amsEditor_copy(setting->tray_id_name, sizeof(setting->tray_id_name), "");
    setting->setting_id[0] = '\0';

    lv_msg_send(XTOUCH_COMMAND_AMS_SET_FILAMENT, NULL);

    ui_amsView = UI_AMS_VIEW_MANAGER;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onFilterClicked(lv_event_t *e)
{
    ui_amsFilter = (int)(intptr_t)lv_event_get_user_data(e);
    ui_amsPage = 0;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onPageUpClicked(lv_event_t *e)
{
    if (ui_amsPage > 0)
    {
        ui_amsPage--;
    }
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onManagerPageUpClicked(lv_event_t *e)
{
    if (ui_amsManagerPage > 0)
    {
        ui_amsManagerPage--;
    }
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onManagerPageDownClicked(lv_event_t *e)
{
    ui_amsManagerPage++;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onPageDownClicked(lv_event_t *e)
{
    ui_amsPage++;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomClicked(lv_event_t *e)
{
    XTouchAmsTray *tray = ui_amsEditor_current_tray();

    // Start from what the slot holds, or from the generic preset of its type.
    if (tray != NULL && tray->tray_type[0] != '\0')
    {
        ui_amsEditor_copy(ui_amsFormType, sizeof(ui_amsFormType), tray->tray_type);
        ui_amsEditor_copy(ui_amsFormColor, sizeof(ui_amsFormColor), tray->tray_color);
        ui_amsEditor_copy(ui_amsFormId, sizeof(ui_amsFormId), tray->tray_info_idx);
        ui_amsFormTempMin = tray->nozzle_temp_min > 0 ? tray->nozzle_temp_min : 190;
        ui_amsFormTempMax = tray->nozzle_temp_max > 0 ? tray->nozzle_temp_max : 240;
    }
    else
    {
        ui_amsEditor_copy(ui_amsFormType, sizeof(ui_amsFormType), "PLA");
        ui_amsEditor_copy(ui_amsFormColor, sizeof(ui_amsFormColor), "FFFFFFFF");
        ui_amsEditor_copy(ui_amsFormId, sizeof(ui_amsFormId), "");
        ui_amsFormTempMin = 190;
        ui_amsFormTempMax = 230;
    }

    ui_amsEditor_copy(ui_amsFormName, sizeof(ui_amsFormName), ui_amsFormType);

    ui_amsView = UI_AMS_VIEW_CUSTOM;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomTypeClicked(lv_event_t *e)
{
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (index >= UI_AMS_MATERIAL_TYPE_COUNT)
    {
        return;
    }

    ui_amsEditor_copy(ui_amsFormType, sizeof(ui_amsFormType), ui_ams_material_types[index]);
    ui_amsEditor_copy(ui_amsFormName, sizeof(ui_amsFormName), ui_ams_material_types[index]);

    // The generic preset of the material gives the printer side id and the
    // temperature range, so a custom entry is always assignable.
    const XTouchMaterial *generic = xtouch_materials_generic_for_type(ui_amsFormType);
    if (generic != NULL)
    {
        ui_amsEditor_copy(ui_amsFormId, sizeof(ui_amsFormId), generic->id);
        ui_amsFormTempMin = generic->temp_min;
        ui_amsFormTempMax = generic->temp_max;
    }

    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomColorClicked(lv_event_t *e)
{
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    if (index >= UI_AMS_COLOR_COUNT)
    {
        return;
    }

    ui_amsEditor_copy(ui_amsFormColor, sizeof(ui_amsFormColor), ui_ams_colors[index]);
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomTempMinDown(lv_event_t *e)
{
    if (ui_amsFormTempMin > 0)
    {
        ui_amsFormTempMin -= 5;
    }
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomTempMinUp(lv_event_t *e)
{
    if (ui_amsFormTempMin < ui_amsFormTempMax - 5)
    {
        ui_amsFormTempMin += 5;
    }
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomTempMaxDown(lv_event_t *e)
{
    if (ui_amsFormTempMax > ui_amsFormTempMin + 5)
    {
        ui_amsFormTempMax -= 5;
    }
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomTempMaxUp(lv_event_t *e)
{
    if (ui_amsFormTempMax < 300)
    {
        ui_amsFormTempMax += 5;
    }
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onCustomIdChanged(lv_event_t *e)
{
    lv_obj_t *target = lv_event_get_target(e);
    const char *text = lv_textarea_get_text(target);
    ui_amsEditor_copy(ui_amsFormId, sizeof(ui_amsFormId), text);
}

static void ui_amsEditor_onCustomSaveClicked(lv_event_t *e)
{    XTouchMaterial material;
    memset(&material, 0, sizeof(material));

    ui_amsEditor_copy(material.id, sizeof(material.id), ui_amsFormId);
    ui_amsEditor_copy(material.type, sizeof(material.type), ui_amsFormType);
    ui_amsEditor_copy(material.name, sizeof(material.name), ui_amsFormName);
    ui_amsEditor_copy(material.color, sizeof(material.color), ui_amsFormColor);
    material.temp_min = ui_amsFormTempMin;
    material.temp_max = ui_amsFormTempMax;
    material.stock = 0;
    material.source = XTOUCH_MATERIAL_SOURCE_CUSTOM;

    if (material.id[0] == '\0')
    {
        // Without a filament id the printer cannot resolve the material, so
        // fall back to the generic preset of the type.
        const XTouchMaterial *generic = xtouch_materials_generic_for_type(material.type);
        if (generic == NULL)
        {
            return;
        }
        ui_amsEditor_copy(material.id, sizeof(material.id), generic->id);
    }

    xtouch_materials_add(material.id, material.type, material.name, material.color,
                         material.temp_min, material.temp_max, material.stock, material.source);

    ui_amsEditor_apply_material(&material);
}

// --- remote source -------------------------------------------------------

static void ui_amsEditor_onSourceClicked(lv_event_t *e)
{
    ui_amsView = UI_AMS_VIEW_SOURCE;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onStatusClicked(lv_event_t *e)
{
    ui_amsView = UI_AMS_VIEW_STATUS;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onSourceInputClicked(lv_event_t *e)
{
    lv_obj_t *target = lv_event_get_target(e);

    if (ui_amsKeyboard == NULL)
    {
        return;
    }

    lv_keyboard_set_textarea(ui_amsKeyboard, target);
    lv_obj_clear_flag(ui_amsKeyboard, LV_OBJ_FLAG_HIDDEN);
}

static void ui_amsEditor_onSourceSaveClicked(lv_event_t *e)
{
    const char *url = (ui_amsUrlInput != NULL) ? lv_textarea_get_text(ui_amsUrlInput) : "";

    // The address is stored without the scheme, so the user only types the
    // host and the port.
    char host[64];
    strncpy(host, url, sizeof(host) - 1);
    host[sizeof(host) - 1] = '\0';

    if (strncmp(host, "http://", 7) == 0)
    {
        memmove(host, host + 7, strlen(host + 7) + 1);
    }
    else if (strncmp(host, "https://", 8) == 0)
    {
        memmove(host, host + 8, strlen(host + 8) + 1);
    }

    char address[64];
    snprintf(address, sizeof(address), "http://%s", host);

    const char *key = (ui_amsKeyInput != NULL) ? lv_textarea_get_text(ui_amsKeyInput) : "";
    xtouch_materials_set_source(address, key);

    ui_amsView = UI_AMS_VIEW_MANAGER;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onSourceRefreshClicked(lv_event_t *e)
{
    int added = xtouch_materials_refresh_remote();

    if (ui_amsView == UI_AMS_VIEW_SOURCE)
    {
        char result[48];
        if (added < 0)
        {
            snprintf(result, sizeof(result), "NO SOURCE CONFIGURED");
        }
        else
        {
            snprintf(result, sizeof(result), "%d MATERIALS LOADED", added);
        }

        lv_obj_t *status = lv_label_create(ui_amsContent);
        lv_label_set_text(status, result);
        lv_obj_set_style_text_color(status, lv_color_hex(added < 0 ? UI_AMS_WARNING : UI_AMS_MUTED), LV_PART_MAIN);
        lv_obj_set_style_text_font(status, &lv_font_montserrat_14, LV_PART_MAIN);
        lv_obj_set_pos(status, 6, 108);
    }
    else
    {
        ui_amsEditor_rebuild();
    }
}

// ---------------------------------------------------------------------------
// views

// One tray tile: colour bar, slot number, material and remaining filament.
static lv_obj_t *ui_amsEditor_createTrayTile(lv_obj_t *parent, const XTouchAmsTray *tray, const char *slotLabel, uintptr_t userData)
{
    lv_obj_t *tile = lv_obj_create(parent);
    lv_obj_set_size(tile, 68, 78);
    lv_obj_set_style_bg_color(tile, lv_color_hex(UI_AMS_TILE_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(tile, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(tile, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(tile, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(tile, 3, LV_PART_MAIN);
    lv_obj_set_flex_flow(tile, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(tile, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *swatch = lv_obj_create(tile);
    lv_obj_set_size(swatch, 62, 6);
    lv_obj_set_style_bg_color(swatch, ui_ams_color_from_hex(tray->tray_color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(swatch, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(swatch, 0, LV_PART_MAIN);

    // Slot number and material share one line to keep the object count (and
    // the LVGL heap) small.
    char title[24];
    snprintf(title, sizeof(title), "%s  %s", slotLabel, tray->tray_type[0] != '\0' ? tray->tray_type : "--");
    lv_obj_t *titleLabel = lv_label_create(tile);
    lv_label_set_text(titleLabel, title);
    lv_obj_set_style_text_color(titleLabel, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(titleLabel, &lv_font_montserrat_14, LV_PART_MAIN);

    char remainText[12];
    if (tray->exist && tray->remain > 0)
    {
        snprintf(remainText, sizeof(remainText), "%d%%", tray->remain);
    }
    else
    {
        snprintf(remainText, sizeof(remainText), "EMPTY");
    }
    lv_obj_t *remain = lv_label_create(tile);
    lv_label_set_text(remain, remainText);
    lv_obj_set_style_text_color(remain, lv_color_hex(UI_AMS_MUTED), LV_PART_MAIN);
    lv_obj_set_style_text_font(remain, &lv_font_montserrat_14, LV_PART_MAIN);

    lv_obj_add_event_cb(tile, ui_amsEditor_onSlotClicked, LV_EVENT_CLICKED, (void *)userData);

    return tile;
}

// The manager shows one unit per page: the LVGL heap of the 2.8 is small
// enough that every unit at once would not fit.
static void ui_amsEditor_buildManager(lv_obj_t *parent)
{
    int unitCount = bambuStatus.ams_unit_count;
    int externalPages = bambuStatus.vt_tray_count > 0 ? 1 : 0;
    int pageCount = unitCount + externalPages;

    if (pageCount <= 0)
    {
        lv_obj_t *empty = ui_amsEditor_createLabel(parent, "NO AMS DETECTED", UI_AMS_MUTED);
        lv_obj_center(empty);
        return;
    }

    if (ui_amsManagerPage >= pageCount)
    {
        ui_amsManagerPage = pageCount - 1;
    }
    if (ui_amsManagerPage < 0)
    {
        ui_amsManagerPage = 0;
    }

    bool isExternalPage = (ui_amsManagerPage >= unitCount);

    lv_obj_t *card = ui_amsEditor_createCard(parent, 300, 92);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);

    char header[48];
    if (isExternalPage)
    {
        snprintf(header, sizeof(header), "EXTERNAL SPOOL");
    }
    else
    {
        XTouchAmsUnit *unit = &bambuStatus.ams_units[ui_amsManagerPage];
        snprintf(header, sizeof(header), "AMS %d   %d%% RH   %.0f C", unit->id + 1, unit->humidity, (double)unit->temp);
    }
    lv_obj_t *headerLabel = ui_amsEditor_createLabel(card, header, UI_AMS_MUTED);

    lv_obj_t *row = lv_obj_create(card);
    lv_obj_set_size(row, 292, 62);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    if (isExternalPage)
    {
        XTouchAmsTray *tray = &bambuStatus.vt_tray[0];
        ui_amsEditor_createTrayTile(row, tray, "EXT", (uintptr_t)(0 << 8 | 0));
    }
    else
    {
        XTouchAmsUnit *unit = &bambuStatus.ams_units[ui_amsManagerPage];

        for (int trayIndex = 0; trayIndex < XTOUCH_AMS_MAX_TRAYS; trayIndex++)
        {
            XTouchAmsTray *tray = &unit->trays[trayIndex];
            char slotLabel[6];
            snprintf(slotLabel, sizeof(slotLabel), "%d", trayIndex + 1);

            uintptr_t userData = (uintptr_t)(((ui_amsManagerPage + 1) << 8) | trayIndex);
            ui_amsEditor_createTrayTile(row, tray, slotLabel, userData);
        }
    }

    // Pager
    lv_obj_t *footer = lv_obj_create(parent);
    lv_obj_set_size(footer, 300, 30);
    lv_obj_set_style_bg_opa(footer, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(footer, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(footer, 0, LV_PART_MAIN);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *previous = ui_amsEditor_createButton(footer, "<", 28, 26, ui_amsEditor_onManagerPageUpClicked, NULL);
    lv_obj_set_pos(previous, 0, 0);

    char pageText[24];
    snprintf(pageText, sizeof(pageText), "%d/%d", ui_amsManagerPage + 1, pageCount);
    lv_obj_t *pageLabel = ui_amsEditor_createLabel(footer, pageText, UI_AMS_MUTED);
    lv_obj_set_width(pageLabel, 46);
    lv_obj_set_style_text_align(pageLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_pos(pageLabel, 32, 2);

    lv_obj_t *next = ui_amsEditor_createButton(footer, ">", 28, 26, ui_amsEditor_onManagerPageDownClicked, NULL);
    lv_obj_set_pos(next, 82, 0);
}

static void ui_amsEditor_buildSlot(lv_obj_t *parent)
{
    XTouchAmsTray *tray = ui_amsEditor_current_tray();

    char title[32];
    if (ui_amsUnit < 0)
    {
        snprintf(title, sizeof(title), "EXTERNAL SPOOL");
    }
    else
    {
        snprintf(title, sizeof(title), "AMS %d   SLOT %d", ui_amsEditor_target_ams_id() + 1, ui_amsTray + 1);
    }
    lv_obj_t *titleLabel = ui_amsEditor_createLabel(parent, title, UI_AMS_TEXT);

    // Current material
    lv_obj_t *card = ui_amsEditor_createCard(parent, 300, 74);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);

    lv_obj_t *swatch = lv_obj_create(card);
    lv_obj_set_size(swatch, 44, 44);
    lv_obj_set_style_bg_color(swatch, ui_ams_color_from_hex(tray != NULL ? tray->tray_color : ""), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(swatch, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(swatch, 4, LV_PART_MAIN);
    lv_obj_set_style_pad_all(swatch, 0, LV_PART_MAIN);

    lv_obj_t *details = lv_obj_create(card);
    lv_obj_set_size(details, 240, 62);
    lv_obj_set_style_bg_opa(details, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(details, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(details, 2, LV_PART_MAIN);
    lv_obj_set_flex_flow(details, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(details, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(details, LV_OBJ_FLAG_SCROLLABLE);

    const char *type = (tray != NULL && tray->tray_type[0] != '\0') ? tray->tray_type : "EMPTY";
    const char *id = (tray != NULL && tray->tray_info_idx[0] != '\0') ? tray->tray_info_idx : "-";
    lv_obj_t *typeLabel = ui_amsEditor_createLabel(details, type, UI_AMS_TEXT);

    char info[48];
    if (tray != NULL && tray->nozzle_temp_max > 0)
    {
        snprintf(info, sizeof(info), "%s   %d-%d C", id, tray->nozzle_temp_min, tray->nozzle_temp_max);
    }
    else
    {
        snprintf(info, sizeof(info), "%s", id);
    }
    lv_obj_t *infoLabel = ui_amsEditor_createLabel(details, info, UI_AMS_MUTED);

    char remainText[24];
    if (tray != NULL && tray->exist && tray->remain > 0)
    {
        snprintf(remainText, sizeof(remainText), "REMAINING %d%%", tray->remain);
    }
    else
    {
        snprintf(remainText, sizeof(remainText), "NO SPOOL DETECTED");
    }
    lv_obj_t *remainLabel = ui_amsEditor_createLabel(details, remainText, UI_AMS_MUTED);

    // Actions
    lv_obj_t *actions = lv_obj_create(parent);
    lv_obj_set_size(actions, 300, 34);
    lv_obj_set_style_bg_opa(actions, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(actions, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(actions, 0, LV_PART_MAIN);
    lv_obj_clear_flag(actions, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *load = ui_amsEditor_createButton(actions, "LOAD", 70, 30, ui_amsEditor_onLoadClicked, NULL);
    lv_obj_set_pos(load, 0, 0);

    lv_obj_t *clear = ui_amsEditor_createButton(actions, "CLEAR", 70, 30, ui_amsEditor_onClearClicked, NULL);
    lv_obj_set_pos(clear, 74, 0);

    lv_obj_t *choose = ui_amsEditor_createButton(actions, "CHOOSE MATERIAL", 150, 30, ui_amsEditor_onChooseClicked, NULL);
    lv_obj_set_style_bg_color(choose, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN);
    lv_obj_set_pos(choose, 150, 0);
}

static void ui_amsEditor_buildPicker(lv_obj_t *parent)
{
    // Material type filters
    lv_obj_t *filters = lv_obj_create(parent);
    lv_obj_set_size(filters, 300, 26);
    lv_obj_set_style_bg_opa(filters, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(filters, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(filters, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(filters, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(filters, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(filters, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *all = ui_amsEditor_createButton(filters, "ALL", 38, 24, ui_amsEditor_onFilterClicked, (void *)(intptr_t)-1);
    if (ui_amsFilter < 0)
    {
        lv_obj_set_style_bg_color(all, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN);
    }

    for (int i = 0; i < ui_amsFilterTypeCount; i++)
    {
        lv_obj_t *chip = ui_amsEditor_createButton(filters, ui_amsFilterTypes[i], 52, 24, ui_amsEditor_onFilterClicked, (void *)(intptr_t)i);
        if (ui_amsFilter == i)
        {
            lv_obj_set_style_bg_color(chip, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN);
        }
    }

    // The rows of the current page
    int total = 0;
    for (int i = 0; i < xtouch_materials_count(); i++)
    {
        const XTouchMaterial *material = xtouch_materials_get(i);
        if (ui_amsFilter >= 0)
        {
            if (ui_amsFilter >= ui_amsFilterTypeCount || strcmp(material->type, ui_amsFilterTypes[ui_amsFilter]) != 0)
            {
                continue;
            }
        }
        total++;
    }

    int pageCount = (total + UI_AMS_PICKER_PAGE_SIZE - 1) / UI_AMS_PICKER_PAGE_SIZE;
    if (pageCount < 1)
    {
        pageCount = 1;
    }
    if (ui_amsPage >= pageCount)
    {
        ui_amsPage = pageCount - 1;
    }
    if (ui_amsPage < 0)
    {
        ui_amsPage = 0;
    }

    int pageStart = ui_amsPage * UI_AMS_PICKER_PAGE_SIZE;
    int matched = 0;
    int shown = 0;

    for (int i = 0; i < xtouch_materials_count() && shown < UI_AMS_PICKER_ROWS; i++)
    {
        const XTouchMaterial *material = xtouch_materials_get(i);

        if (ui_amsFilter >= 0)
        {
            if (ui_amsFilter >= ui_amsFilterTypeCount || strcmp(material->type, ui_amsFilterTypes[ui_amsFilter]) != 0)
            {
                continue;
            }
        }

        if (matched < pageStart)
        {
            matched++;
            continue;
        }
        matched++;

        lv_obj_t *row = lv_obj_create(parent);
        lv_obj_set_size(row, 300, 24);
        lv_obj_set_style_bg_color(row, lv_color_hex(UI_AMS_TILE_BG), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(row, 4, LV_PART_MAIN);
        lv_obj_set_style_pad_all(row, 3, LV_PART_MAIN);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *swatch = lv_obj_create(row);
        lv_obj_set_size(swatch, 14, 14);
        lv_obj_set_style_bg_color(swatch, ui_ams_color_from_hex(material->color), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_border_width(swatch, 0, LV_PART_MAIN);
        lv_obj_set_style_radius(swatch, 3, LV_PART_MAIN);
        lv_obj_set_style_pad_all(swatch, 0, LV_PART_MAIN);

        lv_obj_t *name = ui_amsEditor_createLabel(row, material->name, UI_AMS_TEXT);
        lv_obj_set_width(name, 130);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);

        lv_obj_t *id = ui_amsEditor_createLabel(row, material->id, UI_AMS_MUTED);
        lv_obj_set_width(id, 58);
        lv_obj_set_style_text_align(id, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);

        char temps[16];
        snprintf(temps, sizeof(temps), "%d-%d", material->temp_min, material->temp_max);
        lv_obj_t *temp = ui_amsEditor_createLabel(row, temps, UI_AMS_MUTED);
        lv_obj_set_width(temp, 52);
        lv_obj_set_style_text_align(temp, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);

        char stock[12];
        if (material->stock > 0)
        {
            snprintf(stock, sizeof(stock), "x%d", material->stock);
        }
        else
        {
            snprintf(stock, sizeof(stock), "");
        }
        lv_obj_t *stockLabel = ui_amsEditor_createLabel(row, stock, UI_AMS_ACCENT);
        lv_obj_set_width(stockLabel, 24);
        lv_obj_set_style_text_align(stockLabel, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

        lv_obj_add_event_cb(row, ui_amsEditor_onMaterialClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        shown++;
    }

    if (shown == 0)
    {
        lv_obj_t *empty = ui_amsEditor_createLabel(parent, "NO MATERIALS", UI_AMS_MUTED);
        lv_obj_center(empty);
    }

    // Pager and the manual entry
    lv_obj_t *footer = lv_obj_create(parent);
    lv_obj_set_size(footer, 300, 30);
    lv_obj_set_style_bg_opa(footer, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(footer, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(footer, 0, LV_PART_MAIN);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *previous = ui_amsEditor_createButton(footer, "<", 28, 26, ui_amsEditor_onPageUpClicked, NULL);
    lv_obj_set_pos(previous, 0, 0);

    char pageText[24];
    snprintf(pageText, sizeof(pageText), "%d/%d", ui_amsPage + 1, pageCount);
    lv_obj_t *pageLabel = ui_amsEditor_createLabel(footer, pageText, UI_AMS_MUTED);
    lv_obj_set_width(pageLabel, 46);
    lv_obj_set_style_text_align(pageLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_set_pos(pageLabel, 32, 2);

    lv_obj_t *next = ui_amsEditor_createButton(footer, ">", 28, 26, ui_amsEditor_onPageDownClicked, NULL);
    lv_obj_set_pos(next, 82, 0);

    lv_obj_t *custom = ui_amsEditor_createButton(footer, "CUSTOM", 90, 26, ui_amsEditor_onCustomClicked, NULL);
    lv_obj_set_pos(custom, 206, 0);
}

static void ui_amsEditor_buildCustom(lv_obj_t *parent)
{
    lv_obj_t *titleLabel = ui_amsEditor_createLabel(parent, "CUSTOM MATERIAL", UI_AMS_TEXT);

    // Material type
    for (int row = 0; row < 2; row++)
    {
        lv_obj_t *typeRow = lv_obj_create(parent);
        lv_obj_set_size(typeRow, 300, 24);
        lv_obj_set_style_bg_opa(typeRow, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(typeRow, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(typeRow, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(typeRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(typeRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
        lv_obj_clear_flag(typeRow, LV_OBJ_FLAG_SCROLLABLE);

        for (int column = 0; column < 8; column++)
        {
            int index = row * 8 + column;
            if (index >= (int)UI_AMS_MATERIAL_TYPE_COUNT)
            {
                break;
            }

            lv_obj_t *chip = ui_amsEditor_createButton(typeRow, ui_ams_material_types[index], 36, 22, ui_amsEditor_onCustomTypeClicked, (void *)(uintptr_t)index);
            if (strcmp(ui_amsFormType, ui_ams_material_types[index]) == 0)
            {
                lv_obj_set_style_bg_color(chip, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN);
            }
        }
    }

    // Colour
    for (int row = 0; row < 2; row++)
    {
        lv_obj_t *colorRow = lv_obj_create(parent);
        lv_obj_set_size(colorRow, 300, 22);
        lv_obj_set_style_bg_opa(colorRow, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_border_width(colorRow, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_all(colorRow, 0, LV_PART_MAIN);
        lv_obj_set_flex_flow(colorRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(colorRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
        lv_obj_clear_flag(colorRow, LV_OBJ_FLAG_SCROLLABLE);

        for (int column = 0; column < 6; column++)
        {
            int index = row * 6 + column;
            if (index >= (int)UI_AMS_COLOR_COUNT)
            {
                break;
            }

            lv_obj_t *swatch = lv_obj_create(colorRow);
            lv_obj_set_size(swatch, 20, 20);
            lv_obj_set_style_bg_color(swatch, ui_ams_color_from_hex(ui_ams_colors[index]), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(swatch, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(swatch, 1, LV_PART_MAIN);
            lv_obj_set_style_border_color(swatch, lv_color_hex(UI_AMS_BG), LV_PART_MAIN);
            lv_obj_set_style_radius(swatch, 10, LV_PART_MAIN);
            lv_obj_set_style_pad_all(swatch, 0, LV_PART_MAIN);
            lv_obj_add_flag(swatch, LV_OBJ_FLAG_CLICKABLE);

            if (strcmp(ui_amsFormColor, ui_ams_colors[index]) == 0)
            {
                lv_obj_set_style_border_color(swatch, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
                lv_obj_set_style_border_width(swatch, 2, LV_PART_MAIN);
            }

            lv_obj_add_event_cb(swatch, ui_amsEditor_onCustomColorClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)index);
        }
    }

    // Nozzle temperature range
    lv_obj_t *tempRow = lv_obj_create(parent);
    lv_obj_set_size(tempRow, 300, 26);
    lv_obj_set_style_bg_opa(tempRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(tempRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(tempRow, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(tempRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tempRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(tempRow, LV_OBJ_FLAG_SCROLLABLE);

    char minText[16];
    snprintf(minText, sizeof(minText), "MIN %d", ui_amsFormTempMin);
    lv_obj_t *minLabel = ui_amsEditor_createLabel(tempRow, minText, UI_AMS_TEXT);
    lv_obj_set_width(minLabel, 78);

    ui_amsEditor_createButton(tempRow, "-", 28, 24, ui_amsEditor_onCustomTempMinDown, NULL);
    ui_amsEditor_createButton(tempRow, "+", 28, 24, ui_amsEditor_onCustomTempMinUp, NULL);

    char maxText[16];
    snprintf(maxText, sizeof(maxText), "MAX %d", ui_amsFormTempMax);
    lv_obj_t *maxLabel = ui_amsEditor_createLabel(tempRow, maxText, UI_AMS_TEXT);
    lv_obj_set_width(maxLabel, 78);

    ui_amsEditor_createButton(tempRow, "-", 28, 24, ui_amsEditor_onCustomTempMaxDown, NULL);
    ui_amsEditor_createButton(tempRow, "+", 28, 24, ui_amsEditor_onCustomTempMaxUp, NULL);

    // Filament id
    lv_obj_t *idRow = lv_obj_create(parent);
    lv_obj_set_size(idRow, 300, 28);
    lv_obj_set_style_bg_opa(idRow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(idRow, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(idRow, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(idRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(idRow, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(idRow, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *idLabel = ui_amsEditor_createLabel(idRow, "ID", UI_AMS_MUTED);
    lv_obj_set_width(idLabel, 26);

    lv_obj_t *idInput = lv_textarea_create(idRow);
    lv_obj_set_size(idInput, 150, 26);
    lv_textarea_set_one_line(idInput, true);
    lv_textarea_set_max_length(idInput, XTOUCH_MATERIAL_ID_MAX - 1);
    lv_textarea_set_text(idInput, ui_amsFormId);
    lv_obj_set_style_text_color(idInput, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(idInput, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_add_event_cb(idInput, ui_amsEditor_onCustomIdChanged, LV_EVENT_VALUE_CHANGED, NULL);

    // Actions
    lv_obj_t *actions = lv_obj_create(parent);
    lv_obj_set_size(actions, 300, 30);
    lv_obj_set_style_bg_opa(actions, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(actions, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(actions, 0, LV_PART_MAIN);
    lv_obj_clear_flag(actions, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *cancel = ui_amsEditor_createButton(actions, "CANCEL", 90, 28, ui_amsEditor_onCloseClicked, NULL);
    lv_obj_set_pos(cancel, 0, 0);

    lv_obj_t *save = ui_amsEditor_createButton(actions, "SAVE", 90, 28, ui_amsEditor_onCustomSaveClicked, NULL);
    lv_obj_set_style_bg_color(save, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN);
    lv_obj_set_pos(save, 206, 0);
}

// --- status source -------------------------------------------------------

// The fields of the status source, in the order they appear on screen.
typedef enum
{
    UI_AMS_FIELD_HOST = 0,
    UI_AMS_FIELD_PORT,
    UI_AMS_FIELD_USER,
    UI_AMS_FIELD_PASSWORD,
    UI_AMS_FIELD_PREFIX,
    UI_AMS_FIELD_SERIAL,
    UI_AMS_FIELD_TOPIC,
    UI_AMS_FIELD_URL,
    UI_AMS_FIELD_KEY,
} ui_ams_field_t;

// Copies a field of the source configuration into the settings.
static void ui_amsEditor_store_field(ui_ams_field_t field, const char *value)
{
    switch (field)
    {
    case UI_AMS_FIELD_HOST:
        strncpy(xTouchConfig.xTouchBrokerHost, value, sizeof(xTouchConfig.xTouchBrokerHost) - 1);
        xTouchConfig.xTouchBrokerHost[sizeof(xTouchConfig.xTouchBrokerHost) - 1] = '\0';
        break;
    case UI_AMS_FIELD_PORT:
        xTouchConfig.xTouchBrokerPort = atoi(value);
        break;
    case UI_AMS_FIELD_USER:
        strncpy(xTouchConfig.xTouchBrokerUser, value, sizeof(xTouchConfig.xTouchBrokerUser) - 1);
        xTouchConfig.xTouchBrokerUser[sizeof(xTouchConfig.xTouchBrokerUser) - 1] = '\0';
        break;
    case UI_AMS_FIELD_PASSWORD:
        strncpy(xTouchConfig.xTouchBrokerPassword, value, sizeof(xTouchConfig.xTouchBrokerPassword) - 1);
        xTouchConfig.xTouchBrokerPassword[sizeof(xTouchConfig.xTouchBrokerPassword) - 1] = '\0';
        break;
    case UI_AMS_FIELD_PREFIX:
        strncpy(xTouchConfig.xTouchTopicPrefix, value, sizeof(xTouchConfig.xTouchTopicPrefix) - 1);
        xTouchConfig.xTouchTopicPrefix[sizeof(xTouchConfig.xTouchTopicPrefix) - 1] = '\0';
        break;
    case UI_AMS_FIELD_SERIAL:
        strncpy(xTouchConfig.xTouchRemoteSerial, value, sizeof(xTouchConfig.xTouchRemoteSerial) - 1);
        xTouchConfig.xTouchRemoteSerial[sizeof(xTouchConfig.xTouchRemoteSerial) - 1] = '\0';
        break;
    case UI_AMS_FIELD_TOPIC:
        strncpy(xTouchConfig.xTouchStatusTopic, value, sizeof(xTouchConfig.xTouchStatusTopic) - 1);
        xTouchConfig.xTouchStatusTopic[sizeof(xTouchConfig.xTouchStatusTopic) - 1] = '\0';
        break;
    case UI_AMS_FIELD_URL:
        strncpy(xTouchConfig.xTouchBambuddyUrl, value, sizeof(xTouchConfig.xTouchBambuddyUrl) - 1);
        xTouchConfig.xTouchBambuddyUrl[sizeof(xTouchConfig.xTouchBambuddyUrl) - 1] = '\0';
        break;
    case UI_AMS_FIELD_KEY:
        strncpy(xTouchConfig.xTouchBambuddyApiKey, value, sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1);
        xTouchConfig.xTouchBambuddyApiKey[sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1] = '\0';
        break;
    default:
        break;
    }
}

static void ui_amsEditor_onStatusFieldChanged(lv_event_t *e)
{
    lv_obj_t *target = lv_event_get_target(e);
    uintptr_t field = (uintptr_t)lv_event_get_user_data(e);
    const char *text = lv_textarea_get_text(target);

    char buffer[96];
    strncpy(buffer, text, sizeof(buffer) - 1);
    buffer[sizeof(buffer) - 1] = '\0';

    ui_amsEditor_store_field((ui_ams_field_t)field, buffer);
}

static void ui_amsEditor_onStatusModeClicked(lv_event_t *e)
{
    int mode = (int)(intptr_t)lv_event_get_user_data(e);
    xTouchConfig.xTouchDataSource = mode;
    xtouch_datasource_save_config();
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onStatusDoneClicked(lv_event_t *e)
{
    xtouch_datasource_save_config();
    ui_amsView = UI_AMS_VIEW_MANAGER;
    ui_amsEditor_rebuild();
}

// One labelled input row.
static lv_obj_t *ui_amsEditor_createFieldRow(lv_obj_t *parent, const char *label, const char *value, lv_coord_t labelWidth, lv_coord_t inputWidth, uintptr_t field)
{
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_size(row, 300, 24);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *labelObject = ui_amsEditor_createLabel(row, label, UI_AMS_MUTED);
    lv_obj_set_width(labelObject, labelWidth);

    lv_obj_t *input = lv_textarea_create(row);
    lv_obj_set_size(input, inputWidth, 22);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 95);
    lv_textarea_set_text(input, value != NULL ? value : "");
    lv_obj_set_style_text_color(input, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(input, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_add_event_cb(input, ui_amsEditor_onSourceInputClicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(input, ui_amsEditor_onStatusFieldChanged, LV_EVENT_VALUE_CHANGED, (void *)field);

    return row;
}

static void ui_amsEditor_buildStatus(lv_obj_t *parent)
{
    lv_obj_t *titleLabel = ui_amsEditor_createLabel(parent, "STATUS SOURCE", UI_AMS_TEXT);

    // The choice of the source. Five sources do not fit on one line of a
    // 2.8 inch screen, so they stand in two lines of three and two.
    const char *modeNames[] = {"PRINTER", "BAM MQTT", "BAM REST", "HA MQTT", "CLOUD"};
    const int modeWidths[] = {86, 104, 104, 104, 90};

    lv_obj_t *modesFirst = lv_obj_create(parent);
    lv_obj_set_size(modesFirst, 300, 24);
    lv_obj_set_style_bg_opa(modesFirst, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(modesFirst, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(modesFirst, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(modesFirst, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(modesFirst, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(modesFirst, 2, LV_PART_MAIN);
    lv_obj_clear_flag(modesFirst, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *modesSecond = lv_obj_create(parent);
    lv_obj_set_size(modesSecond, 300, 24);
    lv_obj_set_style_bg_opa(modesSecond, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(modesSecond, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(modesSecond, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(modesSecond, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(modesSecond, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_column(modesSecond, 2, LV_PART_MAIN);
    lv_obj_clear_flag(modesSecond, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < 5; i++)
    {
        lv_obj_t *row = (i < 3) ? modesFirst : modesSecond;
        lv_obj_t *chip = ui_amsEditor_createButton(row, modeNames[i], modeWidths[i], 22, ui_amsEditor_onStatusModeClicked, (void *)(intptr_t)i);

        if (xTouchConfig.xTouchDataSource == i)
        {
            lv_obj_set_style_bg_color(chip, lv_color_hex(UI_AMS_ACCENT), LV_PART_MAIN);
        }
    }

    char port[8];
    snprintf(port, sizeof(port), "%d", xTouchConfig.xTouchBrokerPort);

    // Only the fields the chosen source needs are shown, so the screen stays
    // readable on a 2.8 inch display.
    switch (xTouchConfig.xTouchDataSource)
    {
    case XTOUCH_DATASOURCE_BAMBUDDY_MQTT:
        ui_amsEditor_createFieldRow(parent, "BROKER", xTouchConfig.xTouchBrokerHost, 52, 244, UI_AMS_FIELD_HOST);
        ui_amsEditor_createFieldRow(parent, "PORT", port, 52, 50, UI_AMS_FIELD_PORT);
        ui_amsEditor_createFieldRow(parent, "PREFIX", xTouchConfig.xTouchTopicPrefix, 52, 100, UI_AMS_FIELD_PREFIX);
        ui_amsEditor_createFieldRow(parent, "SERIAL", xTouchConfig.xTouchRemoteSerial, 52, 244, UI_AMS_FIELD_SERIAL);
        break;

    case XTOUCH_DATASOURCE_BAMBUDDY_REST:
        ui_amsEditor_createFieldRow(parent, "URL", xTouchConfig.xTouchBambuddyUrl, 52, 244, UI_AMS_FIELD_URL);
        ui_amsEditor_createFieldRow(parent, "KEY", xTouchConfig.xTouchBambuddyApiKey, 52, 244, UI_AMS_FIELD_KEY);
        ui_amsEditor_createFieldRow(parent, "SERIAL", xTouchConfig.xTouchRemoteSerial, 52, 244, UI_AMS_FIELD_SERIAL);
        break;

    case XTOUCH_DATASOURCE_HA_MQTT:
        ui_amsEditor_createFieldRow(parent, "BROKER", xTouchConfig.xTouchBrokerHost, 52, 244, UI_AMS_FIELD_HOST);
        ui_amsEditor_createFieldRow(parent, "PORT", port, 52, 50, UI_AMS_FIELD_PORT);
        ui_amsEditor_createFieldRow(parent, "USER", xTouchConfig.xTouchBrokerUser, 52, 100, UI_AMS_FIELD_USER);
        ui_amsEditor_createFieldRow(parent, "PASS", xTouchConfig.xTouchBrokerPassword, 52, 100, UI_AMS_FIELD_PASSWORD);
        ui_amsEditor_createFieldRow(parent, "TOPIC", xTouchConfig.xTouchStatusTopic, 52, 244, UI_AMS_FIELD_TOPIC);
        break;

    case XTOUCH_DATASOURCE_BAMBU_CLOUD:
    {
        // The account of the user and the printer of the account are not
        // typed on the small screen: they are set in the portal, where there
        // is room for them.
        lv_obj_t *account = ui_amsEditor_createLabel(parent, "", UI_AMS_MUTED);
        lv_obj_set_width(account, 300);
        lv_obj_set_style_text_align(account, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);

        // The name of the printer can be longer than the screen. The text
        // goes on the next line then.
        lv_label_set_long_mode(account, LV_LABEL_LONG_WRAP);

        if (xtouch_cloud_paired())
        {
            lv_label_set_text_fmt(account, "PRINTER: %s", xtouch_cloud_paired_name());
        }
        else
        {
            lv_label_set_text(account, "NO PRINTER IN THE ACCOUNT - USE THE PORTAL");
        }
        break;
    }

    case XTOUCH_DATASOURCE_PRINTER:
    default:
    {
        lv_obj_t *hint = ui_amsEditor_createLabel(parent, "STATUS IS READ FROM THE PRINTER", UI_AMS_MUTED);
        lv_obj_set_width(hint, 300);
        lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        break;
    }
    }

    lv_obj_t *actions = lv_obj_create(parent);
    lv_obj_set_size(actions, 300, 28);
    lv_obj_set_style_bg_opa(actions, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(actions, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(actions, 0, LV_PART_MAIN);
    lv_obj_clear_flag(actions, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *done = ui_amsEditor_createButton(actions, "DONE", 90, 26, ui_amsEditor_onStatusDoneClicked, NULL);
    lv_obj_set_pos(done, 0, 0);
}

// ---------------------------------------------------------------------------
// overlay

static void ui_amsEditor_buildSource(lv_obj_t *parent)
{
    lv_obj_t *titleLabel = ui_amsEditor_createLabel(parent, "MATERIAL SOURCE", UI_AMS_TEXT);

    // Address of the catalogue source. Only the host and the port are typed,
    // the scheme is added by the device.
    lv_obj_t *urlLabel = ui_amsEditor_createLabel(parent, "BAMBUddy ADDRESS", UI_AMS_MUTED);

    ui_amsUrlInput = lv_textarea_create(parent);
    lv_obj_set_size(ui_amsUrlInput, 290, 26);
    lv_obj_set_pos(ui_amsUrlInput, 0, 18);
    lv_textarea_set_one_line(ui_amsUrlInput, true);
    lv_textarea_set_max_length(ui_amsUrlInput, sizeof(xTouchConfig.xTouchBambuddyUrl) - 1);
    lv_textarea_set_text(ui_amsUrlInput, xTouchConfig.xTouchBambuddyUrl);
    lv_obj_set_style_text_color(ui_amsUrlInput, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_amsUrlInput, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_add_event_cb(ui_amsUrlInput, ui_amsEditor_onSourceInputClicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *keyLabel = ui_amsEditor_createLabel(parent, "API KEY (OPTIONAL)", UI_AMS_MUTED);
    lv_obj_set_pos(keyLabel, 0, 50);

    ui_amsKeyInput = lv_textarea_create(parent);
    lv_obj_set_size(ui_amsKeyInput, 290, 26);
    lv_obj_set_pos(ui_amsKeyInput, 0, 68);
    lv_textarea_set_one_line(ui_amsKeyInput, true);
    lv_textarea_set_max_length(ui_amsKeyInput, sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1);
    lv_textarea_set_text(ui_amsKeyInput, xTouchConfig.xTouchBambuddyApiKey);
    lv_obj_set_style_text_color(ui_amsKeyInput, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(ui_amsKeyInput, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_add_event_cb(ui_amsKeyInput, ui_amsEditor_onSourceInputClicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *actions = lv_obj_create(parent);
    lv_obj_set_size(actions, 300, 30);
    lv_obj_set_style_bg_opa(actions, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(actions, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(actions, 0, LV_PART_MAIN);
    lv_obj_clear_flag(actions, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *save = ui_amsEditor_createButton(actions, "SAVE", 90, 28, ui_amsEditor_onSourceSaveClicked, NULL);
    lv_obj_set_pos(save, 0, 0);

    lv_obj_t *refresh = ui_amsEditor_createButton(actions, "REFRESH", 90, 28, ui_amsEditor_onSourceRefreshClicked, NULL);
    lv_obj_set_pos(refresh, 100, 0);

    lv_obj_t *back = ui_amsEditor_createButton(actions, "BACK", 90, 28, ui_amsEditor_onCloseClicked, NULL);
    lv_obj_set_pos(back, 200, 0);
}

static void ui_amsEditor_rebuild(void)
{
    if (ui_amsContent == NULL)
    {
        return;
    }

    lv_obj_clean(ui_amsContent);

    // The keyboard belongs to the source view only.
    if (ui_amsKeyboard != NULL && ui_amsView != UI_AMS_VIEW_SOURCE && ui_amsView != UI_AMS_VIEW_STATUS)
    {
        lv_obj_add_flag(ui_amsKeyboard, LV_OBJ_FLAG_HIDDEN);
    }

    // While a keyboard is up, the fields keep to the upper half of the screen.
    if (ui_amsView == UI_AMS_VIEW_STATUS)
    {
        lv_obj_set_size(ui_amsContent, 308, 96);
    }
    else
    {
        lv_obj_set_size(ui_amsContent, 308, 202);
    }

    switch (ui_amsView)
    {
    case UI_AMS_VIEW_SLOT:
        ui_amsEditor_buildSlot(ui_amsContent);
        break;
    case UI_AMS_VIEW_PICKER:
        ui_amsEditor_buildPicker(ui_amsContent);
        break;
    case UI_AMS_VIEW_CUSTOM:
        ui_amsEditor_buildCustom(ui_amsContent);
        break;
    case UI_AMS_VIEW_SOURCE:
        ui_amsEditor_buildSource(ui_amsContent);
        break;
    case UI_AMS_VIEW_STATUS:
        ui_amsEditor_buildStatus(ui_amsContent);
        break;
    case UI_AMS_VIEW_MANAGER:
    default:
        ui_amsEditor_buildManager(ui_amsContent);
        break;
    }
}

void ui_amsEditor_open(void)
{
    ui_amsEditor_close();

    ui_amsOverlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(ui_amsOverlay, 320, 240);
    lv_obj_center(ui_amsOverlay);
    lv_obj_set_style_bg_color(ui_amsOverlay, lv_color_hex(UI_AMS_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(ui_amsOverlay, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui_amsOverlay, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(ui_amsOverlay, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ui_amsOverlay, 4, LV_PART_MAIN);
    lv_obj_clear_flag(ui_amsOverlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_amsOverlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = lv_label_create(ui_amsOverlay);
    lv_label_set_text(title, "AMS FILAMENT");
    lv_obj_set_style_text_color(title, lv_color_hex(UI_AMS_TEXT), LV_PART_MAIN);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(title, 6, 2);

    lv_obj_t *source = ui_amsEditor_createButton(ui_amsOverlay, "SRC", 34, 22, ui_amsEditor_onSourceClicked, NULL);
    lv_obj_set_pos(source, 242, 0);

    lv_obj_t *status = ui_amsEditor_createButton(ui_amsOverlay, "STS", 34, 22, ui_amsEditor_onStatusClicked, NULL);
    lv_obj_set_pos(status, 204, 0);

    lv_obj_t *close = ui_amsEditor_createButton(ui_amsOverlay, "X", 28, 22, ui_amsEditor_onCloseClicked, NULL);
    lv_obj_set_pos(close, 284, 0);
    ui_amsContent = lv_obj_create(ui_amsOverlay);
    lv_obj_set_size(ui_amsContent, 308, 202);
    lv_obj_set_pos(ui_amsContent, 4, 28);
    lv_obj_set_style_bg_opa(ui_amsContent, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(ui_amsContent, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(ui_amsContent, 0, LV_PART_MAIN);
    lv_obj_set_flex_flow(ui_amsContent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(ui_amsContent, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_scroll_dir(ui_amsContent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(ui_amsContent, LV_SCROLLBAR_MODE_OFF);

    // Keyboard for the source address. It stays hidden until a field is
    // touched, and sits over the lower half of the screen while it is up.
    ui_amsKeyboard = lv_keyboard_create(ui_amsOverlay);
    lv_obj_set_size(ui_amsKeyboard, 320, 112);
    lv_obj_set_pos(ui_amsKeyboard, 0, 128);
    lv_obj_set_style_bg_color(ui_amsKeyboard, lv_color_hex(0x3a3a3c), LV_PART_MAIN);
    lv_obj_add_flag(ui_amsKeyboard, LV_OBJ_FLAG_HIDDEN);

    ui_amsView = UI_AMS_VIEW_MANAGER;
    ui_amsUnit = 0;
    ui_amsTray = 0;

    ui_amsEditor_rebuild();
}

void ui_amsEditor_close(void)
{
    if (ui_amsOverlay != NULL)
    {
        lv_obj_del(ui_amsOverlay);
        ui_amsOverlay = NULL;
        ui_amsContent = NULL;
        ui_amsKeyboard = NULL;
        ui_amsUrlInput = NULL;
        ui_amsKeyInput = NULL;
    }
}
