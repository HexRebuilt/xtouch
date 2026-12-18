#include "../ui.h"
#include "../ui_screen.h"
#include "ui_comp_objectskip.h"
#include "xtouch/objects.h"
#include "xtouch/types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The panel of the objects of the plate.
//
// The panel shows the plate of the printer with the objects that are on it,
// and the user chooses the objects that are to be skipped. The plate is
// drawn with the front of the printer at the bottom, the way the user sees
// the plate when he looks into the printer.
//
// The plate is one object of the framework with a drawing of its own: a
// plate with sixty-four objects on it would be two hundred objects of the
// framework, and the memory of the screen of the device does not have them.

#define UI_OBJ_BG 0x1c1c1e
#define UI_OBJ_CARD 0x2c2c2e
#define UI_OBJ_TILE 0x3a3a3c
#define UI_OBJ_BUTTON 0x48484a
#define UI_OBJ_ACCENT 0x0a84ff
#define UI_OBJ_TEXT 0xffffff
#define UI_OBJ_MUTED 0x8e8e93
#define UI_OBJ_WARNING 0xff453a
#define UI_OBJ_GONE 0x5a5a5c

// The red of the objects that are to be skipped.
//
// The object that the user has touched is red, and the object that the
// printer says is skipped is red as well: the user has to see at a glance
// what the printer is going to skip and what it has skipped already.
//
// The red is a deep one, so that the white number of the object is readable
// on it.
#define UI_OBJ_SKIP 0xd32f2f

// The edge of an object that the printer has skipped already.
//
// The edge of the object that is going to be skipped is white: the two are
// told apart by their edge, and both are red.
#define UI_OBJ_SKIP_DONE 0x7a1a1a

// The size of the plate on the screen, in pixels.
#define UI_OBJ_PLATE_SIZE 176
#define UI_OBJ_PLATE_X 6
#define UI_OBJ_PLATE_Y 28

// The radius of the mark of an object.
#define UI_OBJ_DOT_RADIUS 10

// The room that has to be there before an object is made.
//
// The framework does not look at the room before it makes an object: when
// the memory of the screen is full, it gives back nothing at all, and the
// framework walks over the memory of nothing. The device falls over.
#define UI_OBJ_ROOM_PER_OBJECT 512

static lv_obj_t *ui_objOverlay = NULL;
static lv_obj_t *ui_objPlate = NULL;
static lv_obj_t *ui_objName = NULL;
static lv_obj_t *ui_objHint = NULL;
static lv_obj_t *ui_objCount = NULL;

// The clock that asks whether the plate has been read.
//
// The plate is read in the background, and the answer comes when it comes.
// The clock is in the task of the user interface, so the panel may be drawn
// when the answer is there.
static lv_timer_t *ui_objTimer = NULL;

// The object the finger was on last.
static int ui_objLast = -1;

// The screen that was on the screen when the panel came.
//
// The panel covers the whole screen, so the screen under it is not seen
// while it is there. The memory of the device is small and the panel needs
// a good part of it: the screen under the panel is therefore thrown away,
// and it is built again when the panel goes.
//
// The number -1 means there is no screen to go back to.
static int ui_objReturnScreen = -1;

// What the panel says and how it is put on the screen.
//
// They are said before they are written, because the plate is drawn before
// the text of the panel is set, and the text of the panel is set when the
// plate is touched.
static void ui_obj_say(const char *text);
static void ui_obj_refresh(void);
static void ui_obj_on_skip_result(bool wentOut);

// --- the styles of the panel ------------------------------------------------
//
// The memory of the 2.8 is small: a style of its own for every button and
// every label would take more of it than the screens themselves. Every
// object of the panel shares its styles with the other objects of the same
// kind.
static lv_style_t ui_objStyleOverlay;
static lv_style_t ui_objStylePlain;
static lv_style_t ui_objStyleButton;
static lv_style_t ui_objStyleButtonDown;
static lv_style_t ui_objStyleText;
static lv_style_t ui_objStyleMuted;
static lv_style_t ui_objStyleWarning;
static bool ui_objStylesReady = false;

static void ui_obj_init_styles(void)
{
    if (ui_objStylesReady)
    {
        return;
    }
    ui_objStylesReady = true;

    // The panel of the objects, over the screen of the device.
    lv_style_init(&ui_objStyleOverlay);
    lv_style_set_bg_color(&ui_objStyleOverlay, lv_color_hex(UI_OBJ_BG));
    lv_style_set_bg_opa(&ui_objStyleOverlay, LV_OPA_COVER);
    lv_style_set_border_width(&ui_objStyleOverlay, 0);
    lv_style_set_radius(&ui_objStyleOverlay, 0);
    lv_style_set_pad_all(&ui_objStyleOverlay, 4);
    lv_style_set_text_color(&ui_objStyleOverlay, lv_color_hex(UI_OBJ_TEXT));

    // A box with no background of its own.
    lv_style_init(&ui_objStylePlain);
    lv_style_set_bg_opa(&ui_objStylePlain, LV_OPA_TRANSP);
    lv_style_set_border_width(&ui_objStylePlain, 0);
    lv_style_set_pad_all(&ui_objStylePlain, 0);
    lv_style_set_text_color(&ui_objStylePlain, lv_color_hex(UI_OBJ_TEXT));

    // A button, and the button that is pressed.
    lv_style_init(&ui_objStyleButton);
    lv_style_set_bg_color(&ui_objStyleButton, lv_color_hex(UI_OBJ_BUTTON));
    lv_style_set_bg_opa(&ui_objStyleButton, LV_OPA_COVER);
    lv_style_set_border_width(&ui_objStyleButton, 0);
    lv_style_set_radius(&ui_objStyleButton, 4);
    lv_style_set_pad_all(&ui_objStyleButton, 2);
    lv_style_set_text_color(&ui_objStyleButton, lv_color_hex(UI_OBJ_TEXT));

    lv_style_init(&ui_objStyleButtonDown);
    lv_style_set_bg_color(&ui_objStyleButtonDown, lv_color_hex(UI_OBJ_ACCENT));

    // The text of the panel, the text of a note, and the text of a warning.
    lv_style_init(&ui_objStyleText);
    lv_style_set_text_color(&ui_objStyleText, lv_color_hex(UI_OBJ_TEXT));

    lv_style_init(&ui_objStyleMuted);
    lv_style_set_text_color(&ui_objStyleMuted, lv_color_hex(UI_OBJ_MUTED));

    lv_style_init(&ui_objStyleWarning);
    lv_style_set_text_color(&ui_objStyleWarning, lv_color_hex(UI_OBJ_WARNING));
}

static void ui_obj_free_styles(void)
{
    if (!ui_objStylesReady)
    {
        return;
    }
    ui_objStylesReady = false;

    lv_style_reset(&ui_objStyleOverlay);
    lv_style_reset(&ui_objStylePlain);
    lv_style_reset(&ui_objStyleButton);
    lv_style_reset(&ui_objStyleButtonDown);
    lv_style_reset(&ui_objStyleText);
    lv_style_reset(&ui_objStyleMuted);
    lv_style_reset(&ui_objStyleWarning);
}

// The room that is left in the memory of the screen.
static uint32_t ui_obj_room(void)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.free_size;
}

// Makes an object, when there is room for it.
static lv_obj_t *ui_obj_create(lv_obj_t *parent)
{
    if (parent == NULL)
    {
        return NULL;
    }

    if (ui_obj_room() < UI_OBJ_ROOM_PER_OBJECT)
    {
        return NULL;
    }

    return lv_obj_create(parent);
}

// Makes a text, when there is room for it.
static lv_obj_t *ui_obj_make_label(lv_obj_t *parent)
{
    if (parent == NULL)
    {
        return NULL;
    }

    if (ui_obj_room() < UI_OBJ_ROOM_PER_OBJECT)
    {
        return NULL;
    }

    return lv_label_create(parent);
}

static lv_obj_t *ui_obj_create_label(lv_obj_t *parent, const char *text, lv_style_t *style)
{
    if (parent == NULL)
    {
        return NULL;
    }

    lv_obj_t *label = ui_obj_make_label(parent);

    if (label == NULL)
    {
        return NULL;
    }

    lv_label_set_text(label, text);
    lv_obj_add_style(label, style, 0);
    return label;
}

static lv_obj_t *ui_obj_create_button(lv_obj_t *parent, const char *text, lv_coord_t width, lv_coord_t height,
                                       lv_event_cb_t callback)
{
    if (parent == NULL)
    {
        return NULL;
    }

    lv_obj_t *button = ui_obj_create(parent);

    if (button == NULL)
    {
        return NULL;
    }

    lv_obj_set_size(button, width, height);
    lv_obj_add_style(button, &ui_objStyleButton, 0);
    lv_obj_add_style(button, &ui_objStyleButtonDown, LV_STATE_PRESSED);
    lv_obj_add_flag(button, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *label = ui_obj_make_label(button);

    if (label == NULL)
    {
        lv_obj_del(button);
        return NULL;
    }

    lv_label_set_text(label, text);
    lv_obj_add_style(label, &ui_objStyleText, 0);
    lv_obj_center(label);

    if (callback != NULL)
    {
        lv_obj_add_event_cb(button, callback, LV_EVENT_CLICKED, NULL);
    }

    return button;
}

// --- the plate --------------------------------------------------------------

// The place of an object on the plate, in pixels.
//
// The plate of the printer has its origin in the front left corner: the x
// goes to the right and the y goes away from the front. The drawing has the
// front at the bottom, so the y is turned upside down.
//
// The answer is -1 when the object is not placed: the printer does not
// always say where an object is.
static void ui_obj_place(int index, lv_coord_t *x, lv_coord_t *y)
{
    XTouchPrintObject object;

    if (!xtouch_objects_get(index, &object) || !object.placed)
    {
        *x = -1;
        *y = -1;
        return;
    }

    float bedWidth = 0.0f;
    float bedHeight = 0.0f;

    xtouch_objects_bed(&bedWidth, &bedHeight);

    if (bedWidth <= 0.0f || bedHeight <= 0.0f)
    {
        *x = -1;
        *y = -1;
        return;
    }

    *x = (lv_coord_t)(object.x / bedWidth * (UI_OBJ_PLATE_SIZE - 2));
    *y = (lv_coord_t)((bedHeight - object.y) / bedHeight * (UI_OBJ_PLATE_SIZE - 2));
}

// The object that is under the point that is given.
//
// The point is in the screen. The answer is the number of the object on the
// plate, counted from one, or -1 when there is no object under the point.
int ui_objectSkip_object_at(int x, int y)
{
    if (ui_objPlate == NULL)
    {
        return -1;
    }

    lv_area_t area;
    lv_obj_get_coords(ui_objPlate, &area);

    int best = -1;
    int bestDistance = 0;
    int count = xtouch_objects_count();

    for (int i = 0; i < count; i++)
    {
        lv_coord_t placeX = 0;
        lv_coord_t placeY = 0;

        ui_obj_place(i, &placeX, &placeY);

        if (placeX < 0)
        {
            continue;
        }

        int dx = x - (area.x1 + 1 + placeX);
        int dy = y - (area.y1 + 1 + placeY);
        int distance = dx * dx + dy * dy;

        // The finger is bigger than the mark of the object, so the object
        // under the finger is the one that is nearest to it.
        int reach = UI_OBJ_DOT_RADIUS + 6;

        if (distance > reach * reach)
        {
            continue;
        }

        if (best < 0 || distance < bestDistance)
        {
            best = i;
            bestDistance = distance;
        }
    }

    return best < 0 ? -1 : best + 1;
}

// Draws the plate with the objects that are on it.
static void ui_obj_plate_on_draw(lv_event_t *e)
{
    lv_obj_t *plate = lv_event_get_target(e);
    lv_draw_ctx_t *draw = lv_event_get_draw_ctx(e);

    lv_area_t area;
    lv_obj_get_coords(plate, &area);

    // The bed of the printer.
    lv_draw_rect_dsc_t bed;
    lv_draw_rect_dsc_init(&bed);
    bed.bg_color = lv_color_hex(UI_OBJ_CARD);
    bed.bg_opa = LV_OPA_COVER;
    bed.border_color = lv_color_hex(UI_OBJ_MUTED);
    bed.border_width = 1;
    lv_draw_rect(draw, &bed, &area);

    float bedWidth = 0.0f;
    float bedHeight = 0.0f;
    xtouch_objects_bed(&bedWidth, &bedHeight);

    if (bedWidth <= 0.0f || bedHeight <= 0.0f)
    {
        bedWidth = 256.0f;
        bedHeight = 256.0f;
    }

    // The grid of the bed: a line every sixty-four millimetres.
    lv_draw_line_dsc_t grid;
    lv_draw_line_dsc_init(&grid);
    grid.color = lv_color_hex(UI_OBJ_TILE);
    grid.width = 1;

    for (int mm = 64; mm < (int)bedWidth; mm += 64)
    {
        lv_point_t from;
        lv_point_t to;

        from.x = area.x1 + 1 + (lv_coord_t)((float)mm / bedWidth * (UI_OBJ_PLATE_SIZE - 2));
        from.y = area.y1 + 1;
        to.x = from.x;
        to.y = area.y1 + UI_OBJ_PLATE_SIZE - 1;

        lv_draw_line(draw, &grid, &from, &to);
    }

    for (int mm = 64; mm < (int)bedHeight; mm += 64)
    {
        lv_point_t from;
        lv_point_t to;

        from.x = area.x1 + 1;
        from.y = area.y1 + 1 + (lv_coord_t)((float)mm / bedHeight * (UI_OBJ_PLATE_SIZE - 2));
        to.x = area.x1 + UI_OBJ_PLATE_SIZE - 1;
        to.y = from.y;

        lv_draw_line(draw, &grid, &from, &to);
    }

    // The front of the printer is at the bottom of the drawing.
    lv_point_t frontFrom;
    lv_point_t frontTo;

    frontFrom.x = area.x1 + 1;
    frontFrom.y = area.y1 + UI_OBJ_PLATE_SIZE - 1;
    frontTo.x = area.x1 + UI_OBJ_PLATE_SIZE - 1;
    frontTo.y = frontFrom.y;

    grid.color = lv_color_hex(UI_OBJ_ACCENT);
    grid.width = 2;
    lv_draw_line(draw, &grid, &frontFrom, &frontTo);

    // The word that says where the front of the printer is.
    lv_draw_label_dsc_t front;
    lv_draw_label_dsc_init(&front);
    front.font = &lv_font_montserrat_14;
    front.color = lv_color_hex(UI_OBJ_ACCENT);
    front.align = LV_TEXT_ALIGN_CENTER;

    lv_point_t frontSize;
    lv_txt_get_size(&frontSize, "FRONT", front.font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

    lv_area_t frontArea = {
        area.x1 + 1 + (UI_OBJ_PLATE_SIZE - 2 - frontSize.x) / 2,
        area.y1 + UI_OBJ_PLATE_SIZE - 2 - frontSize.y,
        area.x1 + 1 + (UI_OBJ_PLATE_SIZE - 2 - frontSize.x) / 2 + frontSize.x,
        area.y1 + UI_OBJ_PLATE_SIZE - 2,
    };

    lv_draw_label(draw, &front, &frontArea, "FRONT", NULL);

    // The objects that are on the plate.
    int count = xtouch_objects_count();

    for (int i = 0; i < count; i++)
    {
        XTouchPrintObject object;
        lv_coord_t placeX = 0;
        lv_coord_t placeY = 0;

        ui_obj_place(i, &placeX, &placeY);

        if (placeX < 0 || !xtouch_objects_get(i, &object))
        {
            continue;
        }

        lv_coord_t centreX = area.x1 + 1 + placeX;
        lv_coord_t centreY = area.y1 + 1 + placeY;

        bool gone = object.skipped || xtouch_objects_skipped(object.id);
        bool chosen = xtouch_objects_selected(i);

        lv_draw_rect_dsc_t dot;
        lv_draw_rect_dsc_init(&dot);
        dot.radius = LV_RADIUS_CIRCLE;
        dot.bg_opa = LV_OPA_COVER;
        dot.border_width = 1;

        if (gone)
        {
            // The printer says it is skipped. It cannot be taken back, so it
            // is not a choice any more.
            //
            // It is red as well: the user has to see at a glance what the
            // printer has skipped already and what it is going to skip. The
            // edge is the dark one, and the edge of the object that is going
            // to be skipped is white.
            dot.bg_color = lv_color_hex(UI_OBJ_SKIP);
            dot.border_color = lv_color_hex(UI_OBJ_SKIP_DONE);
        }
        else if (chosen)
        {
            // The user has touched the object: the printer is going to skip
            // it, and the object is red.
            dot.bg_color = lv_color_hex(UI_OBJ_SKIP);
            dot.border_color = lv_color_hex(UI_OBJ_TEXT);
        }
        else
        {
            dot.bg_color = lv_color_hex(UI_OBJ_TILE);
            dot.border_color = lv_color_hex(UI_OBJ_MUTED);
        }

        lv_area_t dotArea = {
            centreX - UI_OBJ_DOT_RADIUS,
            centreY - UI_OBJ_DOT_RADIUS,
            centreX + UI_OBJ_DOT_RADIUS,
            centreY + UI_OBJ_DOT_RADIUS,
        };

        lv_draw_rect(draw, &dot, &dotArea);

        // The number of the object, so the user can tell which object is
        // which.
        char number[8];
        snprintf(number, sizeof(number), "%d", i + 1);

        lv_draw_label_dsc_t text;
        lv_draw_label_dsc_init(&text);
        text.font = &lv_font_montserrat_14;
        text.color = lv_color_hex(UI_OBJ_TEXT);
        text.align = LV_TEXT_ALIGN_CENTER;

        lv_point_t textSize;
        lv_txt_get_size(&textSize, number, text.font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);

        lv_area_t textArea = {
            centreX - textSize.x / 2,
            centreY - textSize.y / 2,
            centreX - textSize.x / 2 + textSize.x,
            centreY - textSize.y / 2 + textSize.y,
        };

        lv_draw_label(draw, &text, &textArea, number, NULL);
    }
}

// The finger is on the plate: the object under it is chosen, or given up.
static void ui_obj_plate_on_released(lv_event_t *e)
{
    lv_indev_t *indev = (lv_indev_t *)lv_event_get_param(e);

    if (indev == NULL || ui_objPlate == NULL)
    {
        return;
    }

    lv_point_t point;
    lv_indev_get_point(indev, &point);

    int object = ui_objectSkip_object_at(point.x, point.y);

    if (object < 0)
    {
        return;
    }

    int index = object - 1;
    XTouchPrintObject entry;

    if (!xtouch_objects_get(index, &entry))
    {
        return;
    }

    if (entry.skipped || xtouch_objects_skipped(entry.id))
    {
        // The printer skipped it already. It cannot be taken back.
        ui_obj_say("THE PRINTER SKIPPED IT ALREADY");
        return;
    }

    ui_objLast = index;
    xtouch_objects_select(index, !xtouch_objects_selected(index));

    ui_obj_refresh();
}

// --- what the panel says ----------------------------------------------------

// Puts a text in the place of the note of the panel.
static void ui_obj_say(const char *text)
{
    if (ui_objHint == NULL || text == NULL)
    {
        return;
    }

    lv_label_set_text(ui_objHint, text);
    lv_obj_set_style_text_color(ui_objHint, lv_color_hex(UI_OBJ_MUTED), LV_PART_MAIN);
}

// Puts a text in the place of the note of the panel and draws the screen.
//
// The question for the plate is asked from this task, and the answer takes a
// moment. The user has to see that the device is working on it, and not a
// screen that stands still.
static void ui_obj_say_and_draw(const char *text)
{
    ui_obj_say(text);

    lv_refr_now(lv_disp_get_default());
}

// The number of the objects that are chosen.
static int ui_obj_chosen(void)
{
    int chosen = 0;
    int count = xtouch_objects_count();

    for (int i = 0; i < count; i++)
    {
        if (xtouch_objects_selected(i))
        {
            chosen++;
        }
    }

    return chosen;
}

// Puts the number of the chosen objects in the place of it.
static void ui_obj_refresh_count(void)
{
    if (ui_objCount == NULL)
    {
        return;
    }

    int count = xtouch_objects_count();
    int chosen = ui_obj_chosen();

    char text[32];

    if (count <= 0)
    {
        snprintf(text, sizeof(text), "NO OBJECTS");
    }
    else
    {
        snprintf(text, sizeof(text), "%d OF %d CHOSEN", chosen, count);
    }

    lv_label_set_text(ui_objCount, text);
}

// The name of the object that was chosen last.
static void ui_obj_refresh_name(void)
{
    if (ui_objName == NULL)
    {
        return;
    }

    if (ui_objLast < 0)
    {
        lv_label_set_text(ui_objName, "");
        return;
    }

    XTouchPrintObject object;

    if (!xtouch_objects_get(ui_objLast, &object))
    {
        lv_label_set_text(ui_objName, "");
        return;
    }

    char text[XTOUCH_OBJECT_NAME_MAX + 8];

    snprintf(text, sizeof(text), "%d %s", ui_objLast + 1, object.name);

    lv_label_set_text(ui_objName, text);
}

// Puts everything on the panel the way it is now.
static void ui_obj_refresh(void)
{
    ui_obj_refresh_count();
    ui_obj_refresh_name();

    if (ui_objPlate != NULL)
    {
        lv_obj_invalidate(ui_objPlate);
    }
}

// The action of the button of the skip.
//
// The name of it is said here, because the build of the test asks for the
// skip by itself, and it does it before the function is written down: a
// function that is called before it is known is a function that the build
// does not take.
static void ui_obj_on_skip_clicked(lv_event_t *e);

// The clock of the panel.
//
// It asks the device whether the plate has been read. The question is made
// in the background, and the answer comes when it comes: the panel says
// "READING THE PLATE" until then.
static void ui_obj_on_tick(lv_timer_t *timer)
{
    (void)timer;

    // The answer of a command that went out late.
    //
    // The command may go out through the API of BambuBuddy, and the answer
    // of the server takes twenty seconds and more. The answer is left where
    // the task of the source can put it, and the panel takes it here.
    bool wentOut = false;

    if (xtouch_objects_take_skip_result_late(&wentOut))
    {
        ui_obj_on_skip_result(wentOut);
    }

    int answer = xtouch_objects_fetch_result();

    if (answer == XTOUCH_OBJECTS_FETCH_NONE)
    {
        return;
    }

    if (answer == XTOUCH_OBJECTS_FETCH_NO_ROOM)
    {
        // The device could not make the task that reads the plate: the
        // instance was never asked, and the panel has to say that the
        // device was the one that could not do it.
        ui_obj_say("THE DEVICE HAS NO ROOM FOR THE PLATE");
    }
    else if (answer < 0)
    {
        ui_obj_say("BAMBUBUDDY DID NOT ANSWER");
    }
    else if (answer == 0)
    {
        ui_obj_say("THERE ARE NO OBJECTS ON THE PLATE");
    }
    else
    {
        ui_obj_say("TAP AN OBJECT ON THE PLATE");
    }

    ui_objLast = -1;
    ui_obj_refresh();

#ifdef XTOUCH_DEBUG_OBJECTS_SKIP
    // The build of the test chooses the first object of the plate and asks
    // for the skip by itself, so the command can be seen on the wire.
    //
    // The plate is read in the background, so the choice is made when the
    // answer comes.
    //
    // The ask is in a build of its own: a command that goes out to the
    // printer is not sent while the picture of the panel is being looked at.
    static bool asked = false;

    if (!asked && answer >= 0)
    {
        asked = true;

        if (xtouch_objects_count() > 0)
        {
            xtouch_objects_select(0, true);
            ui_obj_on_skip_clicked(NULL);
        }
    }
#endif
}

// --- the actions ------------------------------------------------------------

static void ui_obj_on_close_clicked(lv_event_t *e)
{
    (void)e;

    ui_objectSkip_close();
}

static void ui_obj_on_clear_clicked(lv_event_t *e)
{
    (void)e;

    xtouch_objects_clear_selection();
    ui_obj_say("THE CHOICE IS GIVEN UP");
    ui_obj_refresh();
}

static void ui_obj_on_reload_clicked(lv_event_t *e)
{
    (void)e;

    ui_obj_say_and_draw("READING THE PLATE");

    // The plate is read in the background: the question to BambuBuddy takes
    // seconds, and the screen of the device must go on being drawn while it
    // waits.
    xtouch_objects_fetch_async(true);
}

static void ui_obj_on_skip_clicked(lv_event_t *e)
{
    (void)e;

    int count = xtouch_objects_count();

    if (count <= 0)
    {
        ui_obj_say("THERE ARE NO OBJECTS ON THE PLATE");
        return;
    }

    if (!xtouch_objects_printing())
    {
        ui_obj_say("THE PRINTER IS NOT PRINTING");
        return;
    }

    if (!xtouch_objects_can_skip())
    {
        ui_obj_say("THIS PRINTER CANNOT SKIP OBJECTS");
        return;
    }

    int chosen = ui_obj_chosen();

#ifdef XTOUCH_DEBUG_OBJECTS
    printf("[TRACE] the skip: %d objects, %d chosen\n", count, chosen);
#endif

    if (chosen == 0)
    {
        ui_obj_say("CHOOSE AN OBJECT FIRST");
        return;
    }

    // The printer stops the print when every object of the plate is skipped,
    // and the user asked to skip objects, not to stop the print.
    int left = 0;

    for (int i = 0; i < count; i++)
    {
        XTouchPrintObject object;

        if (xtouch_objects_get(i, &object) && !object.skipped && !xtouch_objects_skipped(object.id))
        {
            left++;
        }
    }

    if (chosen >= left)
    {
#ifdef XTOUCH_DEBUG_OBJECTS
        printf("[TRACE] the skip: %d chosen, %d left on the plate\n", chosen, left);
#endif
        ui_obj_say("YOU CANNOT SKIP EVERY OBJECT");
        return;
    }

    // The command goes out to the printer over its own MQTT connection, and
    // that connection can be down. The panel is told what happened, so it
    // does not tell the user that the printer is skipping the objects when
    // the command never left the device.
    ui_obj_say("THE COMMAND IS ON ITS WAY");

    lv_msg_send(XTOUCH_COMMAND_SKIP_OBJECTS, NULL);
}

// What happened to the command of the skip.
static void ui_obj_on_skip_result(bool wentOut)
{
    if (ui_objHint == NULL)
    {
        return;
    }

    if (wentOut)
    {
        ui_obj_say("THE PRINTER SKIPS THEM AFTER THIS LAYER");
        return;
    }

    lv_label_set_text(ui_objHint, "THE COMMAND DID NOT GO OUT. THE PRINTER IS NOT ANSWERING");
    lv_obj_set_style_text_color(ui_objHint, lv_color_hex(UI_OBJ_WARNING), LV_PART_MAIN);
}

// The printer says something new about the objects of the plate.
//
// The panel shows what the printer says, so it is drawn again.
static void ui_obj_on_objects_changed(void)
{
    ui_obj_refresh();
}

// --- the panel --------------------------------------------------------------

// Throws the screen under the panel away.
//
// The screen that is showing cannot be thrown away while it is showing: the
// framework does not allow that. An empty screen takes its place first, and
// the screen that was there is thrown away behind it.
static void ui_obj_throw_the_screen_away(void)
{
    lv_obj_t *screen = lv_scr_act();

    if (screen == NULL)
    {
        return;
    }

    lv_obj_t *empty = ui_screen_empty_takes_the_place();

    if (empty == NULL)
    {
        // There is no room for the empty screen, so the screen under the
        // panel stays. The panel covers it anyway.
        return;
    }

    ui_screen_throw_away(screen);
}

// Takes the panel off the screen.
static void ui_obj_destroy(void)
{
    // The panel does not wait for the outcome of a command any more.
    xtouch_objects_on_skip_result(NULL);
    xtouch_objects_on_changed(NULL);

    // The clock of the panel stops with it: a clock that is still there asks
    // about a panel that is not on the screen any more.
    if (ui_objTimer != NULL)
    {
        lv_timer_del(ui_objTimer);
        ui_objTimer = NULL;
    }

    if (ui_objOverlay != NULL)
    {
        lv_obj_del(ui_objOverlay);
        ui_objOverlay = NULL;
        ui_objPlate = NULL;
        ui_objName = NULL;
        ui_objHint = NULL;
        ui_objCount = NULL;
    }

    ui_obj_free_styles();
}

// Builds the panel and shows it.
static void ui_obj_show(void)
{
    ui_obj_destroy();

    // The screen under the panel is thrown away before the panel is built:
    // the room the panel needs comes out of the screen it covers. A panel
    // that is built on top of a screen that is still there does not fit, and
    // the device falls over when the framework cannot make the objects it
    // needs.
    ui_objReturnScreen = xTouchConfig.currentScreenIndex;
    ui_obj_throw_the_screen_away();

    ui_obj_init_styles();

    ui_objOverlay = ui_obj_create(lv_layer_top());

    if (ui_objOverlay == NULL)
    {
        // There is no room for the panel. The screen that was under it is
        // built again, so the user sees something.
        ui_objectSkip_close();
        return;
    }

    lv_obj_set_size(ui_objOverlay, 320, 240);
    lv_obj_center(ui_objOverlay);
    lv_obj_add_style(ui_objOverlay, &ui_objStyleOverlay, 0);
    lv_obj_clear_flag(ui_objOverlay, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_objOverlay, LV_OBJ_FLAG_CLICKABLE);

    lv_obj_t *title = ui_obj_create_label(ui_objOverlay, "OBJECTS", &ui_objStyleText);

    if (title != NULL)
    {
        lv_obj_set_pos(title, 6, 2);
    }

    // The button of reading the plate again.
    //
    // The button is wide enough for its word: the word "RELOAD" is sixty-one
    // pixels wide in the font of the panel, and a button of fifty-two pixels
    // cuts the word in half.
    lv_obj_t *reload = ui_obj_create_button(ui_objOverlay, "RELOAD", 68, 22, ui_obj_on_reload_clicked);

    if (reload != NULL)
    {
        lv_obj_set_pos(reload, 208, 0);
    }

    lv_obj_t *close = ui_obj_create_button(ui_objOverlay, "X", 28, 22, ui_obj_on_close_clicked);

    if (close != NULL)
    {
        lv_obj_set_pos(close, 284, 0);
    }

    // The plate.
    ui_objPlate = ui_obj_create(ui_objOverlay);

    if (ui_objPlate == NULL)
    {
        ui_objectSkip_close();
        return;
    }

    lv_obj_set_size(ui_objPlate, UI_OBJ_PLATE_SIZE, UI_OBJ_PLATE_SIZE);
    lv_obj_set_pos(ui_objPlate, UI_OBJ_PLATE_X, UI_OBJ_PLATE_Y);
    lv_obj_add_style(ui_objPlate, &ui_objStylePlain, 0);
    lv_obj_clear_flag(ui_objPlate, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui_objPlate, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(ui_objPlate, ui_obj_plate_on_draw, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(ui_objPlate, ui_obj_plate_on_released, LV_EVENT_RELEASED, NULL);

    // The name of the object that was chosen last, and the note of the panel.
    ui_objName = ui_obj_create_label(ui_objOverlay, "", &ui_objStyleText);

    if (ui_objName != NULL)
    {
        lv_obj_set_pos(ui_objName, 188, 30);
        lv_obj_set_width(ui_objName, 126);
        lv_label_set_long_mode(ui_objName, LV_LABEL_LONG_WRAP);
    }

    ui_objHint = ui_obj_create_label(ui_objOverlay, "TAP AN OBJECT ON THE PLATE", &ui_objStyleMuted);

    if (ui_objHint != NULL)
    {
        lv_obj_set_pos(ui_objHint, 188, 84);
        lv_obj_set_width(ui_objHint, 126);
        lv_label_set_long_mode(ui_objHint, LV_LABEL_LONG_WRAP);
    }

    // The row at the foot of the panel.
    lv_obj_t *clear = ui_obj_create_button(ui_objOverlay, "CLEAR", 56, 26, ui_obj_on_clear_clicked);

    if (clear != NULL)
    {
        lv_obj_set_pos(clear, 6, 208);
    }

    ui_objCount = ui_obj_create_label(ui_objOverlay, "", &ui_objStyleMuted);

    if (ui_objCount != NULL)
    {
        lv_obj_set_pos(ui_objCount, 68, 214);
        lv_obj_set_width(ui_objCount, 166);
        lv_obj_set_style_text_align(ui_objCount, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    }

    lv_obj_t *skip = ui_obj_create_button(ui_objOverlay, "SKIP", 74, 26, ui_obj_on_skip_clicked);

    if (skip != NULL)
    {
        lv_obj_set_pos(skip, 240, 208);
    }

    ui_objLast = -1;

    // The clock of the panel asks whether the plate has been read.
    //
    // The clock is made even when the plate is already there: the user may
    // ask for it to be read again with the button of RELOAD.
    if (ui_objTimer == NULL)
    {
        ui_objTimer = lv_timer_create(ui_obj_on_tick, 250, NULL);
    }
    else
    {
        lv_timer_reset(ui_objTimer);
    }

    // The panel wants to know what happened to the command of the skip, and
    // what the printer says about the objects of the plate.
    xtouch_objects_on_skip_result(ui_obj_on_skip_result);
    xtouch_objects_on_changed(ui_obj_on_objects_changed);

    // The list of the objects comes from the place that keeps the file of
    // the print. When the device does not have it yet, it asks for it: the
    // question is answered in the background, and the panel says what came
    // back when it comes.
    if (xtouch_objects_count() == 0)
    {
        if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
        {
            // The printer does not say which objects are on the plate: the
            // list is in the file of the print, and the file is too big for
            // the device to read. The place that keeps the file is the one
            // that can tell.
            ui_obj_say("THE LIST OF THE OBJECTS COMES FROM BAMBUBUDDY. SET IT IN THE SETTINGS");
        }
        else
        {
            ui_obj_say_and_draw("READING THE PLATE");

            xtouch_objects_fetch_async(false);
        }
    }

    ui_obj_refresh();

#ifdef XTOUCH_DEBUG_OBJECTS
    // The build of the test chooses the first object of the plate and asks
    // for the skip by itself, so the command can be seen on the wire.
    //
    // The plate is read in the background, so the choice is made when the
    // answer comes: the clock of the panel does it.
    printf("[TRACE] the objects: %d, printing=%d, can skip=%d, the printer says it can do %llu (%d known)\n",
           xtouch_objects_count(),
           (int)xtouch_objects_printing(),
           (int)xtouch_objects_can_skip(),
           (unsigned long long)bambuStatus.print_fun,
           (int)bambuStatus.print_fun_known);
#endif
}

// The plate of the printer, or NULL when the panel is not open.
lv_obj_t *ui_objectSkip_plate(void)
{
    return ui_objPlate;
}

// Opens the panel of the objects of the plate.
void ui_objectSkip_open(void)
{
    ui_obj_show();
}

// Closes the panel.
//
// The screen that was under the panel is built again: the user goes back to
// the screen he came from, whole as it was.
void ui_objectSkip_close(void)
{
    ui_obj_destroy();

    int back = ui_objReturnScreen;
    ui_objReturnScreen = -1;

    if (back >= 0 && back <= 4)
    {
        loadScreen(back);
    }
}
