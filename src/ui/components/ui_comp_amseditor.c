#include "../ui.h"
#include "ui_comp_amseditor.h"
#include "xtouch/materials.h"
#include "xtouch/materials_catalogue.h"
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

#define UI_AMS_PICKER_COLUMNS 3
#define UI_AMS_PICKER_ROWS 3
#define UI_AMS_PICKER_PAGE_SIZE (UI_AMS_PICKER_COLUMNS * UI_AMS_PICKER_ROWS)
#define UI_AMS_PICKER_PROFILE_ROWS 5
#define UI_AMS_PICKER_PROFILE_PAGE_SIZE UI_AMS_PICKER_PROFILE_ROWS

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

// The picker of the materials has three levels, the way the user chooses a
// filament: the kind of material, the profile of it and the colour of it.
//
// The kinds of material stand in a row at the top that is scrolled sideways:
// there are more of them than fit on the screen. Below the row are the
// profiles of the kind that is chosen and below them the colours of the
// profile. The spools of the user are the first kind of all: they are the
// spools that are on the shelf.
typedef enum
{
    UI_AMS_PICKER_PROFILE = 0,
    UI_AMS_PICKER_COLOUR,
} ui_ams_picker_level_t;

static ui_ams_picker_level_t ui_amsPickerLevel = UI_AMS_PICKER_PROFILE;
static int ui_amsPickerType = 0;    // the kind of material
static int ui_amsPickerProfile = 0; // the profile of the kind
static int ui_amsPickerPage = 0;    // the page of the list that is shown
static bool ui_amsPickerMine = false; // the spools of the user are shown

// The row of the kinds of material. It stands outside the list, so it is
// always on the screen while the user looks for a filament.
static lv_obj_t *ui_amsTypeChips = NULL;

// Form state of the custom material.
static char ui_amsFormType[XTOUCH_MATERIAL_TYPE_MAX];
static char ui_amsFormName[XTOUCH_MATERIAL_NAME_MAX];
static char ui_amsFormColor[XTOUCH_MATERIAL_COLOR_MAX];
static char ui_amsFormId[XTOUCH_MATERIAL_ID_MAX];
static int ui_amsFormTempMin = 190;
static int ui_amsFormTempMax = 240;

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
static lv_obj_t *ui_amsEditor_buildTypeChips(lv_obj_t *parent);
static void ui_amsEditor_createKeyboard(void);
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

// --- the styles of the editor ---------------------------------------------
//
// The memory of the 2.8 is small: a style of its own for every button and
// every label would take more of it than the screens themselves. Every
// object of the editor shares its styles with the other objects of the same
// kind, and the few that need a colour of their own add it on top.
static lv_style_t ui_amsStyleOverlay;
static lv_style_t ui_amsStylePlain;
static lv_style_t ui_amsStyleCard;
static lv_style_t ui_amsStyleTile;
static lv_style_t ui_amsStyleButton;
static lv_style_t ui_amsStyleButtonDown;
static lv_style_t ui_amsStyleChip;
static lv_style_t ui_amsStyleChipDown;
static lv_style_t ui_amsStyleAccent;
static lv_style_t ui_amsStyleText;
static lv_style_t ui_amsStyleMuted;
static lv_style_t ui_amsStyleSwatch;
static lv_style_t ui_amsStyleSwatchFlat;
static lv_style_t ui_amsStyleSwatchBig;
static lv_style_t ui_amsStyleSwatchRound;
static lv_style_t ui_amsStyleSwatchPicked;
static lv_style_t ui_amsStyleRow;
static lv_style_t ui_amsStyleRowTight;
static lv_style_t ui_amsStyleRowStart;
static lv_style_t ui_amsStyleColumn;
static lv_style_t ui_amsStyleColumnMiddle;
static bool ui_amsStylesReady = false;

// Makes the styles of the editor.
//
// They are made when the editor opens and given back when it closes, so the
// memory of the screen under the editor is whole while the editor is away.
// Every screen that is built after them is cheaper.
static void ui_amsEditor_initStyles(void)
{
    if (ui_amsStylesReady)
    {
        return;
    }
    ui_amsStylesReady = true;

    // The panel of the editor, over the screen of the device.
    lv_style_init(&ui_amsStyleOverlay);
    lv_style_set_bg_color(&ui_amsStyleOverlay, lv_color_hex(UI_AMS_BG));
    lv_style_set_bg_opa(&ui_amsStyleOverlay, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleOverlay, 0);
    lv_style_set_radius(&ui_amsStyleOverlay, 0);
    lv_style_set_pad_all(&ui_amsStyleOverlay, 4);
    lv_style_set_text_color(&ui_amsStyleOverlay, lv_color_hex(UI_AMS_TEXT));

    // A box with no background of its own.
    lv_style_init(&ui_amsStylePlain);
    lv_style_set_bg_opa(&ui_amsStylePlain, LV_OPA_TRANSP);
    lv_style_set_border_width(&ui_amsStylePlain, 0);
    lv_style_set_pad_all(&ui_amsStylePlain, 0);
    lv_style_set_text_color(&ui_amsStylePlain, lv_color_hex(UI_AMS_TEXT));

    // The card around a group of texts.
    lv_style_init(&ui_amsStyleCard);
    lv_style_set_bg_color(&ui_amsStyleCard, lv_color_hex(UI_AMS_CARD_BG));
    lv_style_set_bg_opa(&ui_amsStyleCard, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleCard, 0);
    lv_style_set_radius(&ui_amsStyleCard, 6);
    lv_style_set_pad_all(&ui_amsStyleCard, 4);
    lv_style_set_text_color(&ui_amsStyleCard, lv_color_hex(UI_AMS_TEXT));

    // A tile of a list.
    lv_style_init(&ui_amsStyleTile);
    lv_style_set_bg_color(&ui_amsStyleTile, lv_color_hex(UI_AMS_TILE_BG));
    lv_style_set_bg_opa(&ui_amsStyleTile, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleTile, 0);
    lv_style_set_radius(&ui_amsStyleTile, 4);
    lv_style_set_pad_all(&ui_amsStyleTile, 3);
    lv_style_set_text_color(&ui_amsStyleTile, lv_color_hex(UI_AMS_TEXT));

    // A button, and the button that is pressed.
    lv_style_init(&ui_amsStyleButton);
    lv_style_set_bg_color(&ui_amsStyleButton, lv_color_hex(UI_AMS_BUTTON_BG));
    lv_style_set_bg_opa(&ui_amsStyleButton, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleButton, 0);
    lv_style_set_radius(&ui_amsStyleButton, 4);
    lv_style_set_pad_all(&ui_amsStyleButton, 2);
    lv_style_set_text_color(&ui_amsStyleButton, lv_color_hex(UI_AMS_TEXT));

    lv_style_init(&ui_amsStyleButtonDown);
    lv_style_set_bg_color(&ui_amsStyleButtonDown, lv_color_hex(UI_AMS_ACCENT));

    // A small filter, and the filter that is pressed.
    lv_style_init(&ui_amsStyleChip);
    lv_style_set_bg_color(&ui_amsStyleChip, lv_color_hex(UI_AMS_BUTTON_BG));
    lv_style_set_bg_opa(&ui_amsStyleChip, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleChip, 0);
    lv_style_set_radius(&ui_amsStyleChip, 4);
    lv_style_set_pad_left(&ui_amsStyleChip, 6);
    lv_style_set_pad_right(&ui_amsStyleChip, 6);
    lv_style_set_pad_top(&ui_amsStyleChip, 3);
    lv_style_set_pad_bottom(&ui_amsStyleChip, 3);
    lv_style_set_text_color(&ui_amsStyleChip, lv_color_hex(UI_AMS_TEXT));

    lv_style_init(&ui_amsStyleChipDown);
    lv_style_set_bg_color(&ui_amsStyleChipDown, lv_color_hex(UI_AMS_ACCENT));

    // The one that is chosen.
    lv_style_init(&ui_amsStyleAccent);
    lv_style_set_bg_color(&ui_amsStyleAccent, lv_color_hex(UI_AMS_ACCENT));
    lv_style_set_bg_opa(&ui_amsStyleAccent, LV_OPA_COVER);

    // The text of the editor and the text of a note.
    lv_style_init(&ui_amsStyleText);
    lv_style_set_text_color(&ui_amsStyleText, lv_color_hex(UI_AMS_TEXT));

    lv_style_init(&ui_amsStyleMuted);
    lv_style_set_text_color(&ui_amsStyleMuted, lv_color_hex(UI_AMS_MUTED));

    // The colour of a material.
    lv_style_init(&ui_amsStyleSwatch);
    lv_style_set_bg_opa(&ui_amsStyleSwatch, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleSwatch, 0);
    lv_style_set_radius(&ui_amsStyleSwatch, 3);
    lv_style_set_pad_all(&ui_amsStyleSwatch, 0);

    lv_style_init(&ui_amsStyleSwatchFlat);
    lv_style_set_bg_opa(&ui_amsStyleSwatchFlat, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleSwatchFlat, 0);
    lv_style_set_pad_all(&ui_amsStyleSwatchFlat, 0);

    lv_style_init(&ui_amsStyleSwatchBig);
    lv_style_set_bg_opa(&ui_amsStyleSwatchBig, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleSwatchBig, 0);
    lv_style_set_radius(&ui_amsStyleSwatchBig, 4);
    lv_style_set_pad_all(&ui_amsStyleSwatchBig, 0);

    lv_style_init(&ui_amsStyleSwatchRound);
    lv_style_set_bg_opa(&ui_amsStyleSwatchRound, LV_OPA_COVER);
    lv_style_set_border_width(&ui_amsStyleSwatchRound, 1);
    lv_style_set_border_color(&ui_amsStyleSwatchRound, lv_color_hex(UI_AMS_BG));
    lv_style_set_radius(&ui_amsStyleSwatchRound, 10);
    lv_style_set_pad_all(&ui_amsStyleSwatchRound, 0);

    lv_style_init(&ui_amsStyleSwatchPicked);
    lv_style_set_border_width(&ui_amsStyleSwatchPicked, 2);
    lv_style_set_border_color(&ui_amsStyleSwatchPicked, lv_color_hex(UI_AMS_TEXT));

    // The ways the things stand next to each other.
    lv_style_init(&ui_amsStyleRow);
    lv_style_set_layout(&ui_amsStyleRow, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(&ui_amsStyleRow, LV_FLEX_FLOW_ROW);
    lv_style_set_flex_main_place(&ui_amsStyleRow, LV_FLEX_ALIGN_START);
    lv_style_set_flex_cross_place(&ui_amsStyleRow, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(&ui_amsStyleRow, LV_FLEX_ALIGN_START);
    lv_style_set_pad_column(&ui_amsStyleRow, 4);

    lv_style_init(&ui_amsStyleRowTight);
    lv_style_set_layout(&ui_amsStyleRowTight, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(&ui_amsStyleRowTight, LV_FLEX_FLOW_ROW);
    lv_style_set_flex_main_place(&ui_amsStyleRowTight, LV_FLEX_ALIGN_START);
    lv_style_set_flex_cross_place(&ui_amsStyleRowTight, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(&ui_amsStyleRowTight, LV_FLEX_ALIGN_START);
    lv_style_set_pad_column(&ui_amsStyleRowTight, 0);

    lv_style_init(&ui_amsStyleRowStart);
    lv_style_set_layout(&ui_amsStyleRowStart, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(&ui_amsStyleRowStart, LV_FLEX_FLOW_ROW);
    lv_style_set_flex_main_place(&ui_amsStyleRowStart, LV_FLEX_ALIGN_START);
    lv_style_set_flex_cross_place(&ui_amsStyleRowStart, LV_FLEX_ALIGN_START);
    lv_style_set_flex_track_place(&ui_amsStyleRowStart, LV_FLEX_ALIGN_START);
    lv_style_set_pad_column(&ui_amsStyleRowStart, 4);

    lv_style_init(&ui_amsStyleColumn);
    lv_style_set_layout(&ui_amsStyleColumn, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(&ui_amsStyleColumn, LV_FLEX_FLOW_COLUMN);
    lv_style_set_flex_main_place(&ui_amsStyleColumn, LV_FLEX_ALIGN_START);
    lv_style_set_flex_cross_place(&ui_amsStyleColumn, LV_FLEX_ALIGN_START);
    lv_style_set_flex_track_place(&ui_amsStyleColumn, LV_FLEX_ALIGN_START);
    lv_style_set_pad_row(&ui_amsStyleColumn, 0);

    lv_style_init(&ui_amsStyleColumnMiddle);
    lv_style_set_layout(&ui_amsStyleColumnMiddle, LV_LAYOUT_FLEX);
    lv_style_set_flex_flow(&ui_amsStyleColumnMiddle, LV_FLEX_FLOW_COLUMN);
    lv_style_set_flex_main_place(&ui_amsStyleColumnMiddle, LV_FLEX_ALIGN_START);
    lv_style_set_flex_cross_place(&ui_amsStyleColumnMiddle, LV_FLEX_ALIGN_CENTER);
    lv_style_set_flex_track_place(&ui_amsStyleColumnMiddle, LV_FLEX_ALIGN_START);
}

// Gives the memory of the styles back.
//
// The editor is a panel over the screen of the device, so the memory of its
// styles is only needed while it is open. The device has little memory, and
// the screen under the editor needs all of it.
static void ui_amsEditor_freeStyles(void)
{
    if (!ui_amsStylesReady)
    {
        return;
    }
    ui_amsStylesReady = false;

    lv_style_reset(&ui_amsStyleOverlay);
    lv_style_reset(&ui_amsStylePlain);
    lv_style_reset(&ui_amsStyleCard);
    lv_style_reset(&ui_amsStyleTile);
    lv_style_reset(&ui_amsStyleButton);
    lv_style_reset(&ui_amsStyleButtonDown);
    lv_style_reset(&ui_amsStyleChip);
    lv_style_reset(&ui_amsStyleChipDown);
    lv_style_reset(&ui_amsStyleAccent);
    lv_style_reset(&ui_amsStyleText);
    lv_style_reset(&ui_amsStyleMuted);
    lv_style_reset(&ui_amsStyleSwatch);
    lv_style_reset(&ui_amsStyleSwatchFlat);
    lv_style_reset(&ui_amsStyleSwatchBig);
    lv_style_reset(&ui_amsStyleSwatchRound);
    lv_style_reset(&ui_amsStyleSwatchPicked);
    lv_style_reset(&ui_amsStyleRow);
    lv_style_reset(&ui_amsStyleRowTight);
    lv_style_reset(&ui_amsStyleRowStart);
    lv_style_reset(&ui_amsStyleColumn);
    lv_style_reset(&ui_amsStyleColumnMiddle);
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

// How many AMS units the editor shows.
//
// The printer says how many it has. When it does not say anything - the
// printer is asleep, or the status comes from somewhere else than the
// printer itself - the count that was seen last is used, and when there is
// no such count either, one unit is assumed: a printer that has no AMS at
// all still has a place for an external spool.
static int ui_amsEditor_unit_count(void)
{
    if (bambuStatus.ams_unit_count > 0)
    {
        return bambuStatus.ams_unit_count;
    }

    if (xTouchConfig.xTouchAmsUnits > 0)
    {
        return xTouchConfig.xTouchAmsUnits;
    }

    return 1;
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

// A box with no background of its own.
static lv_obj_t *ui_amsEditor_createBox(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_set_size(box, width, height);
    lv_obj_add_style(box, &ui_amsStylePlain, 0);
    lv_obj_clear_flag(box, LV_OBJ_FLAG_SCROLLABLE);
    return box;
}

// A row of things. The way the things stand next to each other is in the
// style of the row.
static lv_obj_t *ui_amsEditor_createRow(lv_obj_t *parent, lv_coord_t width, lv_coord_t height, lv_style_t *layout)
{
    lv_obj_t *row = ui_amsEditor_createBox(parent, width, height);
    lv_obj_add_style(row, layout, 0);
    return row;
}

static lv_obj_t *ui_amsEditor_createCard(lv_obj_t *parent, lv_coord_t width, lv_coord_t height)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, width, height);
    lv_obj_add_style(card, &ui_amsStyleCard, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

// The colour of a material. The colour of every material is its own, so it
// is the one thing that cannot be shared.
static lv_obj_t *ui_amsEditor_createSwatch(lv_obj_t *parent, lv_coord_t width, lv_coord_t height, const char *color, lv_style_t *style)
{
    lv_obj_t *swatch = lv_obj_create(parent);
    lv_obj_set_size(swatch, width, height);
    lv_obj_add_style(swatch, style, 0);
    lv_obj_set_style_bg_color(swatch, ui_ams_color_from_hex(color), LV_PART_MAIN);
    lv_obj_clear_flag(swatch, LV_OBJ_FLAG_SCROLLABLE);
    return swatch;
}

// The width of a text in the font of the user interface.
//
// The font is not fixed in its width, so the width of the letters is asked
// for one by one.
static lv_coord_t ui_amsEditor_textWidth(const char *text, const lv_font_t *font)
{
    if (text == NULL || font == NULL)
    {
        return 0;
    }

    lv_coord_t width = 0;

    for (const char *character = text; *character != '\0'; character++)
    {
        width += lv_font_get_glyph_width(font, (uint32_t)(unsigned char)*character, 0);
    }

    return width;
}

// Cuts a text so it fits in the room it has.
//
// The names of the spools and the kinds of the materials can be longer than
// the row they stand in. The text is cut with dots then, so it never hangs
// over the row next to it.
static void ui_amsEditor_fitText(const char *text, char *out, size_t outLen, lv_coord_t maxWidth, const lv_font_t *font)
{
    if (out == NULL || outLen == 0)
    {
        return;
    }

    if (text == NULL)
    {
        out[0] = '\0';
        return;
    }

    // Two pixels are kept free, so the text never touches the edge of its
    // box.
    lv_coord_t room = maxWidth - 2;

    if (room < 8)
    {
        room = 8;
    }

    size_t length = strlen(text);

    if (length + 1 > outLen)
    {
        length = outLen - 1;
    }

    memcpy(out, text, length);
    out[length] = '\0';

    if (ui_amsEditor_textWidth(out, font) <= room)
    {
        return;
    }

    // The three dots take the room of three letters.
    const char *dots = "...";
    lv_coord_t dotsWidth = ui_amsEditor_textWidth(dots, font);

    while (length > 0)
    {
        length--;
        out[length] = '\0';

        if (ui_amsEditor_textWidth(out, font) + dotsWidth <= room)
        {
            strncat(out, dots, outLen - strlen(out) - 1);
            return;
        }
    }

    strncpy(out, dots, outLen - 1);
    out[outLen - 1] = '\0';
}

static lv_obj_t *ui_amsEditor_createButton(lv_obj_t *parent, const char *text, lv_coord_t width, lv_coord_t height, lv_event_cb_t callback, void *userData)
{
    lv_obj_t *button = lv_obj_create(parent);
    lv_obj_set_size(button, width, height);
    lv_obj_add_style(button, &ui_amsStyleButton, 0);
    lv_obj_add_style(button, &ui_amsStyleButtonDown, LV_STATE_PRESSED);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_add_style(label, &ui_amsStyleText, 0);
    lv_obj_center(label);

    if (callback != NULL)
    {
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, userData);
    }

    return button;
}

// One filter of the list of the materials.
//
// The filter is a label with a background of its own and not a button:
// there can be more than a dozen of them, and every button would cost the
// device memory it does not have.
static lv_obj_t *ui_amsEditor_createChip(lv_obj_t *parent, const char *text, lv_event_cb_t callback, void *userData)
{
    lv_obj_t *chip = lv_label_create(parent);
    lv_label_set_text(chip, text);
    lv_obj_add_style(chip, &ui_amsStyleChip, 0);
    lv_obj_add_style(chip, &ui_amsStyleChipDown, LV_STATE_PRESSED);
    lv_obj_add_flag(chip, LV_OBJ_FLAG_CLICKABLE);

    if (callback != NULL)
    {
        lv_obj_add_event_cb(chip, callback, LV_EVENT_CLICKED, userData);
    }

    return chip;
}

static lv_obj_t *ui_amsEditor_createLabel(lv_obj_t *parent, const char *text, uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_add_style(label, color == UI_AMS_MUTED ? &ui_amsStyleMuted : &ui_amsStyleText, 0);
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

// Puts a material in the slot that is being changed and tells the printer
// about it.
//
// The name of the filament is given apart from the material: a filament of
// the catalogue is named after its profile and its colour, while a spool of
// the user carries its own name.
static void ui_amsEditor_apply_material(const XTouchMaterial *material, const char *name)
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
    ui_amsEditor_copy(setting->tray_id_name, sizeof(setting->tray_id_name),
                      name != NULL && name[0] != '\0' ? name : material->name);
    setting->setting_id[0] = '\0';

    lv_msg_send(XTOUCH_COMMAND_AMS_SET_FILAMENT, NULL);

    ui_amsView = UI_AMS_VIEW_SLOT;
    ui_amsEditor_rebuild();
}

// A spool of the user is chosen.
static void ui_amsEditor_onMaterialClicked(lv_event_t *e)
{
    uintptr_t index = (uintptr_t)lv_event_get_user_data(e);
    const XTouchMaterial *material = xtouch_materials_get((int)index);
    ui_amsEditor_apply_material(material, material != NULL ? material->name : NULL);
}

// A colour of the catalogue is chosen.
static void ui_amsEditor_onColourClicked(lv_event_t *e)
{
    int index = (int)(uintptr_t)lv_event_get_user_data(e);

    XTouchMaterial material;
    if (!xtouch_catalogue_get(index, &material))
    {
        return;
    }

    // The printer names a spool after its profile and its colour.
    char name[XTOUCH_MATERIAL_NAME_MAX];
    if (!xtouch_catalogue_name(index, name, sizeof(name)))
    {
        return;
    }

    ui_amsEditor_apply_material(&material, name);
}

// A kind of material is chosen.
static void ui_amsEditor_onTypeClicked(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);

    if (index < 0)
    {
        // The spools of the user.
        ui_amsPickerMine = true;
    }
    else
    {
        if (index >= xtouch_catalogue_type_count())
        {
            return;
        }

        ui_amsPickerMine = false;
        ui_amsPickerType = index;
        ui_amsPickerProfile = xtouch_catalogue_type_profile(index, 0);
    }

    ui_amsPickerLevel = UI_AMS_PICKER_PROFILE;
    ui_amsPickerPage = 0;
    ui_amsEditor_rebuild();
}

// A profile of the kind of material is chosen: the colours of it are shown.
static void ui_amsEditor_onProfileClicked(lv_event_t *e)
{
    int profile = (int)(uintptr_t)lv_event_get_user_data(e);
    if (profile < 0 || profile >= xtouch_catalogue_profile_count())
    {
        return;
    }

    ui_amsPickerProfile = profile;
    ui_amsPickerLevel = UI_AMS_PICKER_COLOUR;
    ui_amsPickerPage = 0;
    ui_amsEditor_rebuild();
}

// The way back from the colours to the profiles.
static void ui_amsEditor_onBackClicked(lv_event_t *e)
{
    ui_amsPickerLevel = UI_AMS_PICKER_PROFILE;
    ui_amsPickerPage = 0;
    ui_amsEditor_rebuild();
}

static void ui_amsEditor_onChooseClicked(lv_event_t *e)
{
    ui_amsView = UI_AMS_VIEW_PICKER;
    ui_amsPickerLevel = UI_AMS_PICKER_PROFILE;
    ui_amsPickerPage = 0;
    ui_amsPickerMine = false;
    ui_amsPickerType = 0;

    // The kind of material of the slot is the one that is shown first, so the
    // user sees the filaments of the kind that is in the slot.
    XTouchAmsTray *tray = ui_amsEditor_current_tray();
    if (tray != NULL && tray->tray_type[0] != '\0')
    {
        for (int i = 0; i < xtouch_catalogue_type_count(); i++)
        {
            if (strcmp(xtouch_catalogue_type_name(i), tray->tray_type) == 0)
            {
                ui_amsPickerType = i;
                break;
            }
        }
    }

    ui_amsPickerProfile = xtouch_catalogue_type_profile(ui_amsPickerType, 0);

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

// The page before the one that is shown.
static void ui_amsEditor_onPageUpClicked(lv_event_t *e)
{
    if (ui_amsPickerPage > 0)
    {
        ui_amsPickerPage--;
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

// The page after the one that is shown.
static void ui_amsEditor_onPageDownClicked(lv_event_t *e)
{
    ui_amsPickerPage++;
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
    if (index >= (uintptr_t)xtouch_catalogue_type_count())
    {
        return;
    }

    ui_amsEditor_copy(ui_amsFormType, sizeof(ui_amsFormType), xtouch_catalogue_type_name((int)index));
    ui_amsEditor_copy(ui_amsFormName, sizeof(ui_amsFormName), xtouch_catalogue_type_name((int)index));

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

    ui_amsEditor_apply_material(&material, material.name);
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
    lv_obj_add_style(tile, &ui_amsStyleTile, 0);
    lv_obj_add_style(tile, &ui_amsStyleColumnMiddle, 0);
    lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *swatch = ui_amsEditor_createSwatch(tile, 62, 6, tray->tray_color, &ui_amsStyleSwatchFlat);

    // The kind of the material and the number of the slot stand on lines of
    // their own, so a long kind of material is not cut to nothing.
    lv_obj_t *numberLabel = ui_amsEditor_createLabel(tile, slotLabel, UI_AMS_MUTED);

    char kind[32];
    ui_amsEditor_fitText(tray->tray_type[0] != '\0' ? tray->tray_type : "--", kind, sizeof(kind),
                         62, &lv_font_montserrat_14);

    lv_obj_t *titleLabel = ui_amsEditor_createLabel(tile, kind, UI_AMS_TEXT);

    char remainText[12];
    if (tray->exist && tray->remain > 0)
    {
        snprintf(remainText, sizeof(remainText), "%d%%", tray->remain);
    }
    else
    {
        snprintf(remainText, sizeof(remainText), "EMPTY");
    }
    lv_obj_t *remain = ui_amsEditor_createLabel(tile, remainText, UI_AMS_MUTED);

    lv_obj_add_event_cb(tile, ui_amsEditor_onSlotClicked, LV_EVENT_CLICKED, (void *)userData);

    return tile;
}

// The manager shows one unit per page: the LVGL heap of the 2.8 is small
// enough that every unit at once would not fit.
static void ui_amsEditor_buildManager(lv_obj_t *parent)
{
    int unitCount = ui_amsEditor_unit_count();

    // The external spool is always there: a printer without an AMS still
    // has a place for a spool that stands next to it.
    int externalPages = 1;
    int pageCount = unitCount + externalPages;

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
    lv_obj_add_style(card, &ui_amsStyleColumn, 0);

    char header[48];
    if (isExternalPage)
    {
        snprintf(header, sizeof(header), "EXTERNAL SPOOL");
    }
    else
    {
        XTouchAmsUnit *unit = &bambuStatus.ams_units[ui_amsManagerPage];
        if (unit->exist)
        {
            snprintf(header, sizeof(header), "AMS %d   %d%% RH   %.0f C", unit->id + 1, unit->humidity, (double)unit->temp);
        }
        else
        {
            snprintf(header, sizeof(header), "AMS %d   NOT REPORTED", ui_amsManagerPage + 1);
        }
    }
    lv_obj_t *headerLabel = ui_amsEditor_createLabel(card, header, UI_AMS_MUTED);

    lv_obj_t *row = ui_amsEditor_createRow(card, 292, 62, &ui_amsStyleRowStart);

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
    lv_obj_t *footer = ui_amsEditor_createBox(parent, 300, 30);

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
    lv_obj_add_style(card, &ui_amsStyleRow, 0);

    lv_obj_t *swatch = ui_amsEditor_createSwatch(card, 44, 44, tray != NULL ? tray->tray_color : "", &ui_amsStyleSwatchBig);

    lv_obj_t *details = ui_amsEditor_createRow(card, 240, 62, &ui_amsStyleColumn);
    lv_obj_set_style_pad_all(details, 2, LV_PART_MAIN);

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
    lv_obj_t *actions = ui_amsEditor_createBox(parent, 300, 34);

    lv_obj_t *load = ui_amsEditor_createButton(actions, "LOAD", 70, 30, ui_amsEditor_onLoadClicked, NULL);
    lv_obj_set_pos(load, 0, 0);

    lv_obj_t *clear = ui_amsEditor_createButton(actions, "CLEAR", 70, 30, ui_amsEditor_onClearClicked, NULL);
    lv_obj_set_pos(clear, 74, 0);

    lv_obj_t *choose = ui_amsEditor_createButton(actions, "CHOOSE MATERIAL", 150, 30, ui_amsEditor_onChooseClicked, NULL);
    lv_obj_add_style(choose, &ui_amsStyleAccent, 0);
    lv_obj_set_pos(choose, 150, 0);
}

// The row of the kinds of material at the top of the picker.
//
// There are more kinds than fit on the screen, so the row is scrolled
// sideways. The kind that is chosen is scrolled into the view, so the user
// always sees where he is.
//
// The row stands outside the list of the picker: it is the way into the
// filaments, so it is on the screen the whole time.
static lv_obj_t *ui_amsEditor_buildTypeChips(lv_obj_t *parent)
{
    lv_obj_t *chips = ui_amsEditor_createRow(parent, 300, 26, &ui_amsStyleRow);
    lv_obj_set_scroll_dir(chips, LV_DIR_HOR);
    lv_obj_clear_flag(chips, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scrollbar_mode(chips, LV_SCROLLBAR_MODE_OFF);

    // The gesture that scrolls the row sideways must not scroll the list
    // below it.
    lv_obj_add_flag(chips, LV_OBJ_FLAG_SCROLL_CHAIN);

    // The spools of the user come first: they are the spools that are on
    // the shelf.
    if (xtouch_materials_count() > 0)
    {
        lv_obj_t *mine = ui_amsEditor_createChip(chips, "MY SPOOLS", ui_amsEditor_onTypeClicked,
                                                  (void *)(intptr_t)-1);
        if (ui_amsPickerMine)
        {
            lv_obj_add_style(mine, &ui_amsStyleAccent, 0);
            lv_obj_scroll_to_view_recursive(mine, LV_ANIM_OFF);
        }
    }

    for (int i = 0; i < xtouch_catalogue_type_count(); i++)
    {
        lv_obj_t *chip = ui_amsEditor_createChip(chips, xtouch_catalogue_type_name(i),
                                                  ui_amsEditor_onTypeClicked, (void *)(intptr_t)i);
        if (!ui_amsPickerMine && ui_amsPickerType == i)
        {
            lv_obj_add_style(chip, &ui_amsStyleAccent, 0);
            lv_obj_scroll_to_view_recursive(chip, LV_ANIM_OFF);
        }
    }

    return chips;
}

// The bar at the bottom of the picker: the pages of the list and the way
// into a material of the user's own.
static void ui_amsEditor_buildPickerFooter(lv_obj_t *parent, int pageCount)
{
    lv_obj_t *footer = ui_amsEditor_createBox(parent, 300, 30);

    if (pageCount > 1)
    {
        lv_obj_t *previous = ui_amsEditor_createButton(footer, "<", 28, 26, ui_amsEditor_onPageUpClicked, NULL);
        lv_obj_set_pos(previous, 0, 0);

        char pageText[24];
        snprintf(pageText, sizeof(pageText), "%d/%d", ui_amsPickerPage + 1, pageCount);
        lv_obj_t *pageLabel = ui_amsEditor_createLabel(footer, pageText, UI_AMS_MUTED);
        lv_obj_set_width(pageLabel, 46);
        lv_obj_set_style_text_align(pageLabel, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_pos(pageLabel, 32, 2);

        lv_obj_t *next = ui_amsEditor_createButton(footer, ">", 28, 26, ui_amsEditor_onPageDownClicked, NULL);
        lv_obj_set_pos(next, 82, 0);
    }

    lv_obj_t *custom = ui_amsEditor_createButton(footer, "CUSTOM", 90, 26, ui_amsEditor_onCustomClicked, NULL);
    lv_obj_set_pos(custom, 206, 0);
}

// The profiles of the kind of material that is chosen.
//
// A profile is a kind of filament with all the colours it comes in: "PLA
// Basic" is a profile, "Galaxy Black" is a colour of it.
//
// Only the profiles of the page are built, so a kind of material with many
// profiles does not take the memory of the device.
static void ui_amsEditor_buildProfiles(lv_obj_t *parent, int first, int last)
{
    for (int i = first; i < last; i++)
    {
        int profile = xtouch_catalogue_type_profile(ui_amsPickerType, i);
        if (profile < 0)
        {
            continue;
        }

        lv_obj_t *row = lv_obj_create(parent);
        lv_obj_set_size(row, 300, 26);
        lv_obj_add_style(row, &ui_amsStyleTile, 0);
        lv_obj_add_style(row, &ui_amsStyleRow, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);

        // The name of the profile.
        lv_obj_t *name = ui_amsEditor_createLabel(row, xtouch_catalogue_profile_name(profile), UI_AMS_TEXT);
        lv_obj_set_width(name, 180);
        lv_obj_set_style_text_align(name, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);

        // How many colours it comes in.
        char countText[16];
        snprintf(countText, sizeof(countText), "%d COLOURS", xtouch_catalogue_profile_size(profile));
        lv_obj_t *colours = ui_amsEditor_createLabel(row, countText, UI_AMS_MUTED);
        lv_obj_set_width(colours, 96);
        lv_obj_set_style_text_align(colours, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);

        lv_obj_add_event_cb(row, ui_amsEditor_onProfileClicked, LV_EVENT_CLICKED,
                            (void *)(uintptr_t)profile);
    }
}

// The spools of the user.
//
// They are the spools that are on the shelf, so they are the ones the user
// is looking for most of the time.
static void ui_amsEditor_buildMine(lv_obj_t *parent, int first, int last)
{
    for (int i = first; i < last; i++)
    {
        const XTouchMaterial *material = xtouch_materials_get(i);

        lv_obj_t *row = lv_obj_create(parent);
        lv_obj_set_size(row, 300, 26);
        lv_obj_add_style(row, &ui_amsStyleTile, 0);
        lv_obj_add_style(row, &ui_amsStyleRow, 0);
        lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);

        lv_obj_t *swatch = ui_amsEditor_createSwatch(row, 16, 16, material->color, &ui_amsStyleSwatch);

        // The name of the spool and the facts of it stand next to each other.
        char facts[40];
        snprintf(facts, sizeof(facts), "%s  %d-%d", material->id, material->temp_min, material->temp_max);

        if (material->stock > 0)
        {
            char stock[8];
            snprintf(stock, sizeof(stock), "  x%d", material->stock);
            strncat(facts, stock, sizeof(facts) - strlen(facts) - 1);
        }

        lv_coord_t room = 268 - ui_amsEditor_textWidth(facts, &lv_font_montserrat_14) - 8;
        char nameText[XTOUCH_MATERIAL_NAME_MAX + 4];
        ui_amsEditor_fitText(material->name, nameText, sizeof(nameText), room, &lv_font_montserrat_14);

        char line[XTOUCH_MATERIAL_NAME_MAX + 48];
        snprintf(line, sizeof(line), "%s  %s", nameText, facts);

        lv_obj_t *text = ui_amsEditor_createLabel(row, line, UI_AMS_TEXT);
        lv_obj_set_width(text, 268);
        lv_obj_set_style_text_align(text, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);

        lv_obj_add_event_cb(row, ui_amsEditor_onMaterialClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
    }
}

// The colours of the profile that is chosen.
//
// The colours stand in a grid of squares: the colour itself is the quickest
// way to know a filament, and the name of it stands under it.
static void ui_amsEditor_buildColours(lv_obj_t *parent)
{
    int first = xtouch_catalogue_profile_first(ui_amsPickerProfile);
    int size = xtouch_catalogue_profile_size(ui_amsPickerProfile);

    // The way back to the profiles, the name of the profile and the
    // temperatures of the nozzle.
    lv_obj_t *header = ui_amsEditor_createRow(parent, 300, 24, &ui_amsStyleRow);

    lv_obj_t *back = ui_amsEditor_createButton(header, "< BACK", 62, 22, ui_amsEditor_onBackClicked, NULL);
    lv_obj_set_pos(back, 0, 0);

    // The name of the profile is cut, so it never stands over the
    // temperatures of it.
    char profileName[40];
    ui_amsEditor_fitText(xtouch_catalogue_profile_name(ui_amsPickerProfile), profileName,
                         sizeof(profileName), 170, &lv_font_montserrat_14);

    lv_obj_t *title = ui_amsEditor_createLabel(header, profileName, UI_AMS_TEXT);
    lv_obj_set_width(title, 170);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN);

    XTouchMaterial profileMaterial;
    if (xtouch_catalogue_get(xtouch_catalogue_profile_first(ui_amsPickerProfile), &profileMaterial))
    {
        char tempText[16];
        snprintf(tempText, sizeof(tempText), "%d-%d", profileMaterial.temp_min, profileMaterial.temp_max);
        lv_obj_t *temps = ui_amsEditor_createLabel(header, tempText, UI_AMS_MUTED);
        lv_obj_set_width(temps, 58);
        lv_obj_set_style_text_align(temps, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    }

    int start = ui_amsPickerPage * UI_AMS_PICKER_PAGE_SIZE;

    for (int row = 0; row < UI_AMS_PICKER_ROWS; row++)
    {
        lv_obj_t *line = ui_amsEditor_createRow(parent, 300, 38, &ui_amsStyleRowTight);

        for (int column = 0; column < UI_AMS_PICKER_COLUMNS; column++)
        {
            int index = start + row * UI_AMS_PICKER_COLUMNS + column;
            if (index >= size)
            {
                break;
            }

            XTouchMaterial material;
            if (!xtouch_catalogue_get(first + index, &material))
            {
                continue;
            }

            lv_obj_t *cell = lv_obj_create(line);
            lv_obj_set_size(cell, 100, 36);
            lv_obj_add_style(cell, &ui_amsStylePlain, 0);
            lv_obj_add_style(cell, &ui_amsStyleColumnMiddle, 0);
            lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *swatch = ui_amsEditor_createSwatch(cell, 96, 16, material.color, &ui_amsStyleSwatch);
            lv_obj_add_flag(swatch, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(swatch, ui_amsEditor_onColourClicked, LV_EVENT_CLICKED,
                                (void *)(uintptr_t)(first + index));

            // The name of the colour under the colour itself. A name that is
            // too long is cut, so it never stands over the colour next to it.
            char colourName[40];
            ui_amsEditor_fitText(xtouch_catalogue_colour_name(first + index), colourName,
                                 sizeof(colourName), 100, &lv_font_montserrat_14);

            lv_obj_t *label = ui_amsEditor_createLabel(cell, colourName, UI_AMS_TEXT);
            lv_obj_set_width(label, 100);
            lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        }
    }
}

// The picker of the materials.
//
// It has three levels: the kind of material is chosen in the row at the top,
// the profile of it in the list below it and the colour of it in the grid of
// the colours.
static void ui_amsEditor_buildPicker(lv_obj_t *parent)
{
    int pageCount = 1;

    if (ui_amsPickerMine)
    {
        // The spools of the user.
        int total = xtouch_materials_count();
        pageCount = (total + UI_AMS_PICKER_PROFILE_PAGE_SIZE - 1) / UI_AMS_PICKER_PROFILE_PAGE_SIZE;
        if (pageCount < 1)
        {
            pageCount = 1;
        }
        if (ui_amsPickerPage >= pageCount)
        {
            ui_amsPickerPage = pageCount - 1;
        }
        if (ui_amsPickerPage < 0)
        {
            ui_amsPickerPage = 0;
        }

        int first = ui_amsPickerPage * UI_AMS_PICKER_PROFILE_PAGE_SIZE;
        int last = first + UI_AMS_PICKER_PROFILE_PAGE_SIZE;
        if (last > total)
        {
            last = total;
        }

        ui_amsEditor_buildMine(parent, first, last);

        if (total == 0)
        {
            lv_obj_t *empty = ui_amsEditor_createLabel(parent, "NO SPOOLS OF YOUR OWN", UI_AMS_MUTED);
            lv_obj_center(empty);
        }
    }
    else if (ui_amsPickerLevel == UI_AMS_PICKER_COLOUR)
    {
        // The colours of the profile.
        int size = xtouch_catalogue_profile_size(ui_amsPickerProfile);
        pageCount = (size + UI_AMS_PICKER_PAGE_SIZE - 1) / UI_AMS_PICKER_PAGE_SIZE;
        if (pageCount < 1)
        {
            pageCount = 1;
        }
        if (ui_amsPickerPage >= pageCount)
        {
            ui_amsPickerPage = pageCount - 1;
        }
        if (ui_amsPickerPage < 0)
        {
            ui_amsPickerPage = 0;
        }

        ui_amsEditor_buildColours(parent);
    }
    else
    {
        // The profiles of the kind of material.
        int total = xtouch_catalogue_type_profile_count(ui_amsPickerType);
        pageCount = (total + UI_AMS_PICKER_PROFILE_PAGE_SIZE - 1) / UI_AMS_PICKER_PROFILE_PAGE_SIZE;
        if (pageCount < 1)
        {
            pageCount = 1;
        }
        if (ui_amsPickerPage >= pageCount)
        {
            ui_amsPickerPage = pageCount - 1;
        }
        if (ui_amsPickerPage < 0)
        {
            ui_amsPickerPage = 0;
        }

        int first = ui_amsPickerPage * UI_AMS_PICKER_PROFILE_PAGE_SIZE;
        int last = first + UI_AMS_PICKER_PROFILE_PAGE_SIZE;
        if (last > total)
        {
            last = total;
        }

        ui_amsEditor_buildProfiles(parent, first, last);
    }

    ui_amsEditor_buildPickerFooter(parent, pageCount);
}

static void ui_amsEditor_buildCustom(lv_obj_t *parent)
{
    lv_obj_t *titleLabel = ui_amsEditor_createLabel(parent, "CUSTOM MATERIAL", UI_AMS_TEXT);

    // Material type
    //
    // There are more kinds of material than fit on the screen, so the row of
    // the kinds is scrolled sideways, the same way the row of the kinds of
    // the picker is.
    lv_obj_t *typeRow = ui_amsEditor_createRow(parent, 300, 26, &ui_amsStyleRow);
    lv_obj_set_scroll_dir(typeRow, LV_DIR_HOR);
    lv_obj_clear_flag(typeRow, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scrollbar_mode(typeRow, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(typeRow, LV_OBJ_FLAG_SCROLL_CHAIN);

    for (int index = 0; index < xtouch_catalogue_type_count(); index++)
    {
        lv_obj_t *chip = ui_amsEditor_createChip(typeRow, xtouch_catalogue_type_name(index),
                                                 ui_amsEditor_onCustomTypeClicked, (void *)(uintptr_t)index);
        if (strcmp(ui_amsFormType, xtouch_catalogue_type_name(index)) == 0)
        {
            lv_obj_add_style(chip, &ui_amsStyleAccent, 0);
            lv_obj_scroll_to_view_recursive(chip, LV_ANIM_OFF);
        }
    }

    // Colour
    for (int row = 0; row < 2; row++)
    {
        lv_obj_t *colorRow = ui_amsEditor_createRow(parent, 300, 22, &ui_amsStyleRow);

        for (int column = 0; column < 6; column++)
        {
            int index = row * 6 + column;
            if (index >= (int)UI_AMS_COLOR_COUNT)
            {
                break;
            }

            lv_obj_t *swatch = ui_amsEditor_createSwatch(colorRow, 20, 20, ui_ams_colors[index], &ui_amsStyleSwatchRound);
            lv_obj_add_flag(swatch, LV_OBJ_FLAG_CLICKABLE);

            if (strcmp(ui_amsFormColor, ui_ams_colors[index]) == 0)
            {
                lv_obj_add_style(swatch, &ui_amsStyleSwatchPicked, 0);
            }

            lv_obj_add_event_cb(swatch, ui_amsEditor_onCustomColorClicked, LV_EVENT_CLICKED, (void *)(uintptr_t)index);
        }
    }

    // Nozzle temperature range
    lv_obj_t *tempRow = ui_amsEditor_createRow(parent, 300, 26, &ui_amsStyleRow);

    char minText[16];
    snprintf(minText, sizeof(minText), "MIN %d", ui_amsFormTempMin);
    lv_obj_t *minLabel = ui_amsEditor_createLabel(tempRow, minText, UI_AMS_TEXT);
    lv_obj_set_width(minLabel, 64);

    ui_amsEditor_createButton(tempRow, "-", 28, 24, ui_amsEditor_onCustomTempMinDown, NULL);
    ui_amsEditor_createButton(tempRow, "+", 28, 24, ui_amsEditor_onCustomTempMinUp, NULL);

    char maxText[16];
    snprintf(maxText, sizeof(maxText), "MAX %d", ui_amsFormTempMax);
    lv_obj_t *maxLabel = ui_amsEditor_createLabel(tempRow, maxText, UI_AMS_TEXT);
    lv_obj_set_width(maxLabel, 64);

    ui_amsEditor_createButton(tempRow, "-", 28, 24, ui_amsEditor_onCustomTempMaxDown, NULL);
    ui_amsEditor_createButton(tempRow, "+", 28, 24, ui_amsEditor_onCustomTempMaxUp, NULL);

    // Filament id
    lv_obj_t *idRow = ui_amsEditor_createRow(parent, 300, 28, &ui_amsStyleRow);

    lv_obj_t *idLabel = ui_amsEditor_createLabel(idRow, "ID", UI_AMS_MUTED);
    lv_obj_set_width(idLabel, 26);

    lv_obj_t *idInput = lv_textarea_create(idRow);
    lv_obj_set_size(idInput, 150, 26);
    lv_textarea_set_one_line(idInput, true);
    lv_textarea_set_max_length(idInput, XTOUCH_MATERIAL_ID_MAX - 1);
    lv_textarea_set_text(idInput, ui_amsFormId);
    lv_obj_add_style(idInput, &ui_amsStyleText, 0);
    lv_obj_add_event_cb(idInput, ui_amsEditor_onCustomIdChanged, LV_EVENT_VALUE_CHANGED, NULL);

    // Actions
    lv_obj_t *actions = ui_amsEditor_createBox(parent, 300, 30);

    lv_obj_t *cancel = ui_amsEditor_createButton(actions, "CANCEL", 90, 28, ui_amsEditor_onCloseClicked, NULL);
    lv_obj_set_pos(cancel, 0, 0);

    lv_obj_t *save = ui_amsEditor_createButton(actions, "SAVE", 90, 28, ui_amsEditor_onCustomSaveClicked, NULL);
    lv_obj_add_style(save, &ui_amsStyleAccent, 0);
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
    lv_obj_t *row = ui_amsEditor_createRow(parent, 300, 24, &ui_amsStyleRow);

    lv_obj_t *labelObject = ui_amsEditor_createLabel(row, label, UI_AMS_MUTED);
    lv_obj_set_width(labelObject, labelWidth);

    lv_obj_t *input = lv_textarea_create(row);
    lv_obj_set_size(input, inputWidth, 22);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 95);
    lv_textarea_set_text(input, value != NULL ? value : "");
    lv_obj_add_style(input, &ui_amsStyleText, 0);
    lv_obj_add_event_cb(input, ui_amsEditor_onSourceInputClicked, LV_EVENT_CLICKED, NULL);
    lv_obj_add_event_cb(input, ui_amsEditor_onStatusFieldChanged, LV_EVENT_VALUE_CHANGED, (void *)field);

    return row;
}

static void ui_amsEditor_buildStatus(lv_obj_t *parent)
{
    // The user types the address of the source here.
    ui_amsEditor_createKeyboard();

    lv_obj_t *titleLabel = ui_amsEditor_createLabel(parent, "STATUS SOURCE", UI_AMS_TEXT);

    // The choice of the source. Five sources do not fit on one line of a
    // 2.8 inch screen, so they stand in two lines of three and two.
    const char *modeNames[] = {"PRINTER", "BAM MQTT", "BAM REST", "HA MQTT", "CLOUD"};
    const int modeWidths[] = {86, 104, 104, 104, 90};

    lv_obj_t *modesFirst = ui_amsEditor_createRow(parent, 300, 24, &ui_amsStyleRow);
    lv_obj_t *modesSecond = ui_amsEditor_createRow(parent, 300, 24, &ui_amsStyleRow);

    for (int i = 0; i < 5; i++)
    {
        lv_obj_t *row = (i < 3) ? modesFirst : modesSecond;
        lv_obj_t *chip = ui_amsEditor_createButton(row, modeNames[i], modeWidths[i], 22, ui_amsEditor_onStatusModeClicked, (void *)(intptr_t)i);

        if (xTouchConfig.xTouchDataSource == i)
        {
            lv_obj_add_style(chip, &ui_amsStyleAccent, 0);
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

    lv_obj_t *actions = ui_amsEditor_createBox(parent, 300, 28);

    lv_obj_t *done = ui_amsEditor_createButton(actions, "DONE", 90, 26, ui_amsEditor_onStatusDoneClicked, NULL);
    lv_obj_set_pos(done, 0, 0);
}

// The keyboard of the editor.
//
// The keyboard is only made when the user has to type something: it takes a
// lot of room in the memory of the device, and the list of the materials
// needs every byte it can get.
static void ui_amsEditor_createKeyboard(void)
{
    if (ui_amsKeyboard != NULL)
    {
        return;
    }

    ui_amsKeyboard = lv_keyboard_create(ui_amsOverlay);
    lv_obj_set_size(ui_amsKeyboard, 320, 112);
    lv_obj_set_pos(ui_amsKeyboard, 0, 128);
    lv_obj_set_style_bg_color(ui_amsKeyboard, lv_color_hex(0x3a3a3c), LV_PART_MAIN);
    lv_obj_add_flag(ui_amsKeyboard, LV_OBJ_FLAG_HIDDEN);
}

// ---------------------------------------------------------------------------
// overlay

static void ui_amsEditor_buildSource(lv_obj_t *parent)
{
    // The user types the address of the catalogue here.
    ui_amsEditor_createKeyboard();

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
    lv_obj_add_style(ui_amsUrlInput, &ui_amsStyleText, 0);
    lv_obj_add_event_cb(ui_amsUrlInput, ui_amsEditor_onSourceInputClicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *keyLabel = ui_amsEditor_createLabel(parent, "API KEY (OPTIONAL)", UI_AMS_MUTED);
    lv_obj_set_pos(keyLabel, 0, 50);

    ui_amsKeyInput = lv_textarea_create(parent);
    lv_obj_set_size(ui_amsKeyInput, 290, 26);
    lv_obj_set_pos(ui_amsKeyInput, 0, 68);
    lv_textarea_set_one_line(ui_amsKeyInput, true);
    lv_textarea_set_max_length(ui_amsKeyInput, sizeof(xTouchConfig.xTouchBambuddyApiKey) - 1);
    lv_textarea_set_text(ui_amsKeyInput, xTouchConfig.xTouchBambuddyApiKey);
    lv_obj_add_style(ui_amsKeyInput, &ui_amsStyleText, 0);
    lv_obj_add_event_cb(ui_amsKeyInput, ui_amsEditor_onSourceInputClicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *actions = ui_amsEditor_createBox(parent, 300, 30);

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

    // The row of the kinds of material belongs to the picker alone. It is
    // taken away when the picker is left.
    if (ui_amsTypeChips != NULL)
    {
        lv_obj_del(ui_amsTypeChips);
        ui_amsTypeChips = NULL;
    }

    // The keyboard is only there when the user has to type something. When
    // the view changes, the keyboard goes away, so the memory it takes is
    // free for the screen that is being built.
    if (ui_amsKeyboard != NULL && ui_amsView != UI_AMS_VIEW_SOURCE && ui_amsView != UI_AMS_VIEW_STATUS)
    {
        lv_obj_del(ui_amsKeyboard);
        ui_amsKeyboard = NULL;
        ui_amsUrlInput = NULL;
        ui_amsKeyInput = NULL;
    }

    // While a keyboard is up, the fields keep to the upper half of the screen.
    if (ui_amsView == UI_AMS_VIEW_STATUS)
    {
        lv_obj_set_size(ui_amsContent, 308, 96);
        lv_obj_set_pos(ui_amsContent, 4, 28);
    }
    else if (ui_amsView == UI_AMS_VIEW_PICKER)
    {
        // The row of the kinds of material stands above the list, so the
        // list is shorter.
        lv_obj_set_size(ui_amsContent, 308, 176);
        lv_obj_set_pos(ui_amsContent, 4, 56);
    }
    else
    {
        lv_obj_set_size(ui_amsContent, 308, 202);
        lv_obj_set_pos(ui_amsContent, 4, 28);
    }

    switch (ui_amsView)
    {
    case UI_AMS_VIEW_SLOT:
        ui_amsEditor_buildSlot(ui_amsContent);
        break;
    case UI_AMS_VIEW_PICKER:
        // The row of the kinds of material is the way into the filaments, so
        // it stands outside the list and is on the screen the whole time.
        ui_amsTypeChips = ui_amsEditor_buildTypeChips(ui_amsOverlay);
        lv_obj_set_pos(ui_amsTypeChips, 4, 28);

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

// Builds the editor and shows the view that is asked for.
//
// The manager shows the units of the AMS, a slot shows what is in one slot
// and what can be put in it.
static void ui_amsEditor_show(int unit, int tray, int view)
{
    ui_amsEditor_close();

    ui_amsEditor_initStyles();

    ui_amsOverlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(ui_amsOverlay, 320, 240);
    lv_obj_center(ui_amsOverlay);
    lv_obj_add_style(ui_amsOverlay, &ui_amsStyleOverlay, 0);
    lv_obj_clear_flag(ui_amsOverlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_amsOverlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = ui_amsEditor_createLabel(ui_amsOverlay, "AMS FILAMENT", UI_AMS_TEXT);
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
    lv_obj_add_style(ui_amsContent, &ui_amsStylePlain, 0);
    lv_obj_add_style(ui_amsContent, &ui_amsStyleColumn, 0);
    lv_obj_set_scroll_dir(ui_amsContent, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(ui_amsContent, LV_SCROLLBAR_MODE_OFF);

    // Keyboard for the source address. It stays hidden until a field is
    // touched, and sits over the lower half of the screen while it is up.
    ui_amsKeyboard = NULL;

    ui_amsView = view;
    ui_amsUnit = unit;
    ui_amsTray = tray;

    ui_amsEditor_rebuild();
}

void ui_amsEditor_open(void)
{
    ui_amsEditor_show(0, 0, UI_AMS_VIEW_MANAGER);
}

void ui_amsEditor_open_slot(int unit, int tray)
{
    ui_amsEditor_show(unit, tray, UI_AMS_VIEW_SLOT);
}

void ui_amsEditor_close(void)
{
    if (ui_amsOverlay != NULL)
    {
        lv_obj_del(ui_amsOverlay);
        ui_amsOverlay = NULL;
        ui_amsContent = NULL;
        ui_amsKeyboard = NULL;
        ui_amsTypeChips = NULL;
        ui_amsUrlInput = NULL;
        ui_amsKeyInput = NULL;
    }

    // The styles of the editor are only of use while it is open.
    ui_amsEditor_freeStyles();
}
