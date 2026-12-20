// The test of the screen of the provisioning portal.
//
// The screen is the first thing a user sees when the device has no network,
// so it has to show the name, the password and the code of the network in a
// way that can be read and typed on a phone.
//
// The test runs the very same code the device runs and looks at what the
// user would see.
//
// Build and run:
//   ./test/host/ui/build.sh && ./test/host/ui/out/ui_test

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "harness.h"
#include "xtouch/types.h"
#include "xtouch/datasource.h"
#include "xtouch/materials.h"
#include "xtouch/objects.h"
#include "xtouch/status_publish.h"

// The place of the pictures of the screens.
//
// The pictures are written in the work folder of the project and not in the
// temporary folder of the machine: a cut of the power takes the temporary
// folder away, and the pictures of the screens are the proof of what the
// screens look like.
static const char *xtouch_host_picture(const char *name)
{
    static char path[512];

    const char *folder = getenv("XT_HOST_PICTURE_FOLDER");

    if (folder == NULL || folder[0] == '\0')
    {
        folder = ".out/host";
    }

    snprintf(path, sizeof(path), "%s/%s", folder, name);

    return path;
}

// The way the device makes the panels of the top layer and the way it
// changes the screen.
//
// The declaration is written out here instead of including the header of the
// device, because that header brings in the whole of the user interface and
// the test would then have a second copy of every screen of the device.
extern "C" {
void initTopLayer(void);
void loadScreen(int screen);
}

// The way the device throws a screen away.
#include "ui/ui_screen.h"

// Throws the screen that is showing away.
//
// The device throws the screen away when it builds the next one. The harness
// does the same, so the memory a screen needs is the memory it takes on the
// device.
//
// An empty screen takes the place of the screen that is showing: the
// framework cannot draw without a screen, and the screen that is showing
// cannot be thrown away while it is showing.
//
// The empty screen is given back, so the caller can throw it away when the
// next screen is on the screen.
static lv_obj_t *throwTheScreenAway(void)
{
    lv_obj_t *screen = lv_scr_act();
    lv_obj_t *empty = ui_screen_empty_takes_the_place();

    ui_screen_throw_away(screen);

    return empty;
}


// The code of the network is made by the same library the device uses, so
// the test can work out what the code has to look like and compare it with
// what is on the screen.
extern "C" {
#include "qrcodegen.h"
}

// The memory the user interface has on the device.
//
// The number is taken from the framework itself, so the test works with the
// pool of the device and with any other pool the harness is built with.
static size_t uiMemory(void)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.total_size;
}

// The side of the code that joins the network.
#define UI_PROVISION_QR_SIZE 140

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

// Throws a screen away, so the memory of the device is free again.
//
// The screen of the harness is shown first, because the framework does not
// like the screen that is shown to be thrown away.
//
// The empty screen that takes the place stays as the screen that is showing.
// The next screen that is built throws it away, the way the device does.
static void forgetScreen(lv_obj_t **screen)
{
    lv_obj_t *showing = lv_scr_act();
    lv_obj_t *empty = ui_screen_empty_takes_the_place();

    ui_screen_throw_away(showing);

    if (*screen != NULL)
    {
        // The device throws a screen away in one way only, and that way
        // takes the notes of the framework with it. The harness does the
        // same, so the framework never walks over the memory of a screen
        // that is not there any more.
        ui_screen_throw_away(*screen);
        *screen = NULL;
    }

    (void)empty;

    lv_timer_handler();
}

// The area of an object on the screen.
static void areaOf(lv_obj_t *object, lv_area_t *area)
{
    lv_obj_update_layout(object);
    lv_obj_get_coords(object, area);
}

// Every label of the screen, with the text it carries.
#define MAX_LABELS 96

typedef struct
{
    lv_obj_t *object;
    const char *text;
    lv_area_t area;
} LabelEntry;

static int collectLabels(lv_obj_t *parent, LabelEntry *labels, int count)
{
    uint32_t children = lv_obj_get_child_cnt(parent);

    for (uint32_t i = 0; i < children; i++)
    {
        lv_obj_t *child = lv_obj_get_child(parent, i);

        // A hidden object is not on the screen. Its texts are not drawn, so
        // they cannot lie on top of the texts that are.
        //
        // The panels of the top layer of the device are hidden most of the
        // time, and they carry texts of their own.
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN))
        {
            continue;
        }

        if (lv_obj_check_type(child, &lv_label_class))
        {
            if (count >= MAX_LABELS)
            {
                // The screen carries more texts than the list can hold.
                // The rest is left out, but the screen itself is not
                // harmed.
                return count;
            }

            labels[count].object = child;
            labels[count].text = lv_label_get_text(child);
            areaOf(child, &labels[count].area);
            count++;
        }

        count = collectLabels(child, labels, count);
    }

    return count;
}

// Finds the first object of the tree that is of the given family.
static lv_obj_t *findByClass(lv_obj_t *parent, const lv_obj_class_t *wanted)
{
    uint32_t children = lv_obj_get_child_cnt(parent);

    for (uint32_t i = 0; i < children; i++)
    {
        lv_obj_t *child = lv_obj_get_child(parent, i);

        if (lv_obj_has_class(child, wanted))
        {
            return child;
        }

        lv_obj_t *found = findByClass(child, wanted);

        if (found != NULL)
        {
            return found;
        }
    }

    return NULL;
}

// Finds the first label of the tree that carries the given text.
static lv_obj_t *findByText(lv_obj_t *parent, const char *text)
{
    uint32_t children = lv_obj_get_child_cnt(parent);

    for (uint32_t i = 0; i < children; i++)
    {
        lv_obj_t *child = lv_obj_get_child(parent, i);

        if (lv_obj_check_type(child, &lv_label_class))
        {
            const char *value = lv_label_get_text(child);

            if (value != NULL && strstr(value, text) != NULL)
            {
                return child;
            }
        }

        lv_obj_t *found = findByText(child, text);

        if (found != NULL)
        {
            return found;
        }
    }

    return NULL;
}

// Finds the first label of the tree that carries exactly the given text.
//
// The texts of the buttons are often a part of a longer text, so this is
// the way to look for a button that says exactly what is wanted.
static lv_obj_t *findExactText(lv_obj_t *parent, const char *text)
{
    uint32_t children = lv_obj_get_child_cnt(parent);

    for (uint32_t i = 0; i < children; i++)
    {
        lv_obj_t *child = lv_obj_get_child(parent, i);

        if (lv_obj_check_type(child, &lv_label_class))
        {
            const char *value = lv_label_get_text(child);

            if (value != NULL && strcmp(value, text) == 0)
            {
                return child;
            }
        }

        lv_obj_t *found = findExactText(child, text);

        if (found != NULL)
        {
            return found;
        }
    }

    return NULL;
}

// Presses the button that carries the given text, the way the user presses it.
//
// The text of a button of this user interface sits in a label inside the
// button, so the press belongs to the parent of the label. A press on the
// label itself would go nowhere.
static void pressButton(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = findByText(parent, text);

    if (label == NULL)
    {
        return;
    }

    lv_obj_t *button = lv_obj_get_parent(label);

    lv_event_send(button != NULL ? button : label, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();
}

// Presses the button whose text is exactly the given text.
static void pressExact(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = findExactText(parent, text);

    if (label == NULL)
    {
        return;
    }

    lv_obj_t *button = lv_obj_get_parent(label);

    lv_event_send(button != NULL ? button : label, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();
}

// Presses the label that carries the given text, the way the user presses it.
//
// The filters of the list of the materials and the kinds of the material of
// a material of the user are labels and not buttons: the press belongs to
// the label itself and not to the box around it.
static void pressLabel(lv_obj_t *parent, const char *text)
{
    lv_obj_t *label = findExactText(parent, text);

    if (label == NULL)
    {
        return;
    }

    lv_event_send(label, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();
}

// Whether the object can really be seen.
//
// An object inside a hidden object is not on the screen, even though the
// hidden object itself carries the flag.
static bool isReallyVisible(lv_obj_t *object)
{
    for (lv_obj_t *current = object; current != NULL; current = lv_obj_get_parent(current))
    {
        if (lv_obj_has_flag(current, LV_OBJ_FLAG_HIDDEN))
        {
            return false;
        }
    }

    return true;
}

// The part of the screen where an object can really be seen.
//
// An object can stand outside of the screen when it is in a box that is
// scrolled: the box shows a part of its content, and the rest is reached by
// scrolling. The area of the box is the limit of what can be seen.
static void visibleAreaOf(lv_obj_t *object, lv_area_t *area)
{
    areaOf(object, area);

    for (lv_obj_t *parent = lv_obj_get_parent(object); parent != NULL; parent = lv_obj_get_parent(parent))
    {
        lv_area_t parentArea;
        areaOf(parent, &parentArea);

        // The visible part is the part both have in common.
        if (area->x1 < parentArea.x1)
        {
            area->x1 = parentArea.x1;
        }
        if (area->y1 < parentArea.y1)
        {
            area->y1 = parentArea.y1;
        }
        if (area->x2 > parentArea.x2)
        {
            area->x2 = parentArea.x2;
        }
        if (area->y2 > parentArea.y2)
        {
            area->y2 = parentArea.y2;
        }
    }
}

// Whether the user can scroll to a text that is not on the screen.
static bool canBeScrolledTo(lv_obj_t *object)
{
    for (lv_obj_t *parent = lv_obj_get_parent(object); parent != NULL; parent = lv_obj_get_parent(parent))
    {
        if (lv_obj_has_flag(parent, LV_OBJ_FLAG_SCROLLABLE))
        {
            return true;
        }
    }

    return false;
}

// Writes down how much memory the screen is using.
static void memoryMark(const char *what)
{
    printf("  [mem] %-26s used %6u free %6u peak %6u objects %d\n", what,
           (unsigned int)harness_memory_used(),
           (unsigned int)harness_memory_free(),
           (unsigned int)harness_memory_peak(),
           harness_count(lv_layer_top()));
}

// Draws the whole screen again.
//
// The framework only paints the parts of the screen that have changed, so
// the picture of the harness can hold the pixels of an older place of a
// text. The layout is looked at after a complete painting, so what is seen
// is what the user sees.
static void redrawEverything(void)
{
    lv_obj_invalidate(lv_scr_act());
    lv_obj_invalidate(lv_layer_top());

    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());
}

// Where the text of a label stands inside the box of the label.
//
// The text can stand in the middle of its box or at its right end, so the
// place of the text is asked for instead of being assumed.
static void textPlace(lv_obj_t *object, const lv_area_t *area, lv_coord_t textWidth, lv_coord_t *x, lv_coord_t *y)
{
    lv_coord_t padLeft = lv_obj_get_style_pad_left(object, LV_PART_MAIN);
    lv_coord_t padRight = lv_obj_get_style_pad_right(object, LV_PART_MAIN);
    lv_coord_t padTop = lv_obj_get_style_pad_top(object, LV_PART_MAIN);

    lv_coord_t left = area->x1 + padLeft;
    lv_coord_t room = (area->x2 - area->x1 + 1) - padLeft - padRight;

    lv_text_align_t align = lv_obj_get_style_text_align(object, LV_PART_MAIN);

    if (align == LV_TEXT_ALIGN_CENTER)
    {
        left += (room - textWidth) / 2;
    }
    else if (align == LV_TEXT_ALIGN_RIGHT)
    {
        left += room - textWidth;
    }

    *x = left;
    *y = area->y1 + padTop;
}

// Every object of a screen has to stand on the screen.
//
// An object that stands outside of the screen is an object the user cannot
// see, and an object that stands half outside is an object that is cut in
// half. The objects that are in a box that can be scrolled are the
// exception: the box shows a part of them, and the rest is reached by
// scrolling.
//
// The number of the objects that were looked at is put in the counter, so
// the test can say that a screen is not empty.
static void checkTheObjectsAreOnTheScreen(lv_obj_t *parent, const char *screen, int *count)
{
    uint32_t children = lv_obj_get_child_cnt(parent);

    for (uint32_t i = 0; i < children; i++)
    {
        lv_obj_t *child = lv_obj_get_child(parent, i);

        // An object that is hidden is not on the screen, and neither is
        // anything that is inside it.
        if (lv_obj_has_flag(child, LV_OBJ_FLAG_HIDDEN))
        {
            continue;
        }

        lv_area_t area;

        areaOf(child, &area);

        bool onScreen = area.x1 >= 0 && area.y1 >= 0 &&
                        area.x2 < 320 && area.y2 < 240;

        char what[220];

        snprintf(what, sizeof(what), "the object of the %s stands on the screen", screen);
        check(onScreen || canBeScrolledTo(child), what);

        (*count)++;

        checkTheObjectsAreOnTheScreen(child, screen, count);
    }
}

// The colour that is behind a text.
//
// The text of a screen stands on a card, and the card stands on the
// background of the screen. The corner of the box of the text is not part of
// the text — the text has a margin around it — and the colour that is there
// is the colour the text is seen against.
//
// When the text fills its own box, there is no corner that is free of it, and
// the colour of the screen is the answer.
static lv_color_t backgroundBehind(lv_obj_t *label, const lv_area_t *textArea,
                                   lv_color_t fallback)
{
    lv_area_t box;

    areaOf(label, &box);

    const lv_coord_t corners[4][2] = {
        {box.x1, box.y1},
        {box.x2, box.y1},
        {box.x1, box.y2},
        {box.x2, box.y2},
    };

    for (int i = 0; i < 4; i++)
    {
        lv_coord_t x = corners[i][0];
        lv_coord_t y = corners[i][1];

        // A corner that the text reaches is not the background.
        if (textArea->x1 <= x && x <= textArea->x2 &&
            textArea->y1 <= y && y <= textArea->y2)
        {
            continue;
        }

        lv_color_t colour;

        if (harness_pixel(x, y, &colour))
        {
            return colour;
        }
    }

    return fallback;
}

// Whether the text is a window into a mark.
//
// The mark of the device is drawn in two colours: the whole mark in grey and
// a part of it in green. The green part is a label that floats on top of the
// grey one and is narrower than the mark. Its text is wider than its own
// box on purpose — the box is the window that lets the green part through.
static bool isAWindowIntoAMark(lv_obj_t *label)
{
    lv_obj_t *parent = lv_obj_get_parent(label);

    if (parent == NULL || !lv_obj_check_type(parent, &lv_label_class))
    {
        return false;
    }

    return lv_obj_has_flag(label, LV_OBJ_FLAG_FLOATING);
}

// The part of the text the user can really see.
//
// The framework draws a text in the box of its label without the margin of
// the label. A text with a negative margin stands outside of its own box on
// purpose, and the framework draws it there — so the place of the text is
// the place of the content of the label, and not the place of the label.
//
// The part of a box that can be scrolled is cut off by the box, so the
// visible part of the text is the part that both the content of the label
// and the boxes above it have in common.
static void visibleContentOf(lv_obj_t *object, lv_area_t *area)
{
    lv_obj_get_content_coords(object, area);

    for (lv_obj_t *parent = lv_obj_get_parent(object); parent != NULL; parent = lv_obj_get_parent(parent))
    {
        lv_area_t parentArea;

        areaOf(parent, &parentArea);

        if (area->x1 < parentArea.x1)
        {
            area->x1 = parentArea.x1;
        }
        if (area->y1 < parentArea.y1)
        {
            area->y1 = parentArea.y1;
        }
        if (area->x2 > parentArea.x2)
        {
            area->x2 = parentArea.x2;
        }
        if (area->y2 > parentArea.y2)
        {
            area->y2 = parentArea.y2;
        }
    }
}

// Whether the text of the label is cut on purpose.
//
// A text that is cut with three dots or that scrolls is cut on purpose: the
// box of the label is the limit of what the user sees. A text that is
// wrapped is not cut at all: it stands on more than one line.
static bool textIsCutOnPurpose(lv_obj_t *label)
{
    lv_label_long_mode_t mode = lv_label_get_long_mode(label);

    return mode == LV_LABEL_LONG_DOT ||
           mode == LV_LABEL_LONG_SCROLL ||
           mode == LV_LABEL_LONG_SCROLL_CIRCULAR;
}

// Looks at every text of a screen and says what is wrong with it.
//
// Every text has to fit the place it is drawn in, it has to stand on the
// screen and it must not lie on top of another text. The name of the screen
// is part of every message, so a failure says which screen is broken.
//
// The colour of the background is the colour the text stands out from. When
// it is zero, the check of the paint is left out.
static void checkTheLayout(lv_obj_t *root, uint32_t background, const char *screen)
{
    LabelEntry labels[MAX_LABELS];
    int count = collectLabels(root, labels, 0);

    char what[220];

    snprintf(what, sizeof(what), "the screen of the %s does not carry more texts than the test can hold", screen);
    printf("  the %s carries %d texts\n", screen, count);
    check(count < MAX_LABELS, what);

    // The screen has to be drawn before the text can be looked at.
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    for (int i = 0; i < count; i++)
    {
        const char *text = labels[i].text != NULL ? labels[i].text : "";

        // An empty text draws nothing, so there is nothing to look at.
        if (text[0] == '\0')
        {
            continue;
        }

        // The place the text is drawn in.
        lv_area_t place;
        lv_obj_get_content_coords(labels[i].object, &place);

        // The part of the text the user can see. A text in a box that is
        // scrolled can be outside of the screen.
        lv_area_t content;
        visibleContentOf(labels[i].object, &content);

        bool onScreen = content.x1 <= content.x2 && content.y1 <= content.y2 &&
                        content.x1 >= 0 && content.y1 >= 0 &&
                        content.x2 < 320 && content.y2 < 240;

        snprintf(what, sizeof(what),
                 "the text \"%s\" of the %s is on the screen or can be scrolled to", text, screen);
        check(onScreen || canBeScrolledTo(labels[i].object), what);

        // How big the text is. A text that is wrapped stands in the width of
        // its own place, so the width is given to the measure.
        lv_coord_t room = LV_COORD_MAX;

        if (lv_label_get_long_mode(labels[i].object) == LV_LABEL_LONG_WRAP)
        {
            room = place.x2 - place.x1 + 1;
        }

        lv_point_t size;
        lv_txt_get_size(&size, text, lv_obj_get_style_text_font(labels[i].object, LV_PART_MAIN),
                        lv_obj_get_style_text_letter_space(labels[i].object, LV_PART_MAIN),
                        lv_obj_get_style_text_line_space(labels[i].object, LV_PART_MAIN),
                        room, LV_TEXT_FLAG_NONE);

        // A window into a mark is wider than its own box on purpose: the
        // box is the window that lets the green part of the mark through.
        bool window = isAWindowIntoAMark(labels[i].object);

        if (!window && !textIsCutOnPurpose(labels[i].object))
        {
            snprintf(what, sizeof(what),
                     "the text \"%s\" of the %s fits its place (%d by %d in a place of %d by %d)",
                     text, screen, (int)size.x, (int)size.y,
                     (int)(place.x2 - place.x1 + 1),
                     (int)(place.y2 - place.y1 + 1));
            check(size.x <= (place.x2 - place.x1 + 1), what);
        }

        snprintf(what, sizeof(what),
                 "the text \"%s\" of the %s fits the height of its place (%d by %d in a place of %d by %d)",
                 text, screen, (int)size.x, (int)size.y,
                 (int)(place.x2 - place.x1 + 1),
                 (int)(place.y2 - place.y1 + 1));
        check(size.y <= (place.y2 - place.y1 + 1), what);

        printf("  the text \"%s\" of the %s is %d by %d pixels at %d,%d\n",
               text, screen, (int)size.x, (int)size.y,
               (int)place.x1, (int)place.y1);

        // The text has to be really on the screen: an object can be there
        // and still be hidden behind something else.
        if (background != 0 && onScreen && !lv_obj_has_flag(labels[i].object, LV_OBJ_FLAG_HIDDEN))
        {
            snprintf(what, sizeof(what), "the text \"%s\" of the %s is really on the screen", text, screen);

            // The colour behind the text is the colour that is really there,
            // and not the colour of the screen: the text of a card stands on
            // the card, and the card has a colour of its own.
            lv_color_t behind = backgroundBehind(labels[i].object, &content,
                                                 lv_color_hex(background));

            check(harness_count_different(&content, behind) > 0, what);
        }

        for (int j = i + 1; j < count; j++)
        {
            const char *other = labels[j].text != NULL ? labels[j].text : "";

            if (other[0] == '\0')
            {
                continue;
            }

            lv_area_t otherContent;
            visibleContentOf(labels[j].object, &otherContent);

            // Two texts that are not on the screen cannot lie on top of
            // each other.
            bool otherOnScreen = otherContent.x1 <= otherContent.x2 &&
                                 otherContent.y1 <= otherContent.y2;

            if (!onScreen || !otherOnScreen)
            {
                continue;
            }

            // A text that stands in a text is a text that stands in a text:
            // the mark of the device is drawn in two colours, and the second
            // colour is a text that floats in the first one.
            bool oneInTheOther = false;

            for (lv_obj_t *place = labels[i].object; place != NULL; place = lv_obj_get_parent(place))
            {
                if (place == labels[j].object)
                {
                    oneInTheOther = true;
                    break;
                }
            }

            if (!oneInTheOther)
            {
                for (lv_obj_t *place = labels[j].object; place != NULL; place = lv_obj_get_parent(place))
                {
                    if (place == labels[i].object)
                    {
                        oneInTheOther = true;
                        break;
                    }
                }
            }

            if (oneInTheOther)
            {
                continue;
            }

            bool overlap = !(content.x2 < otherContent.x1 ||
                             otherContent.x2 < content.x1 ||
                             content.y2 < otherContent.y1 ||
                             otherContent.y2 < content.y1);

            snprintf(what, sizeof(what),
                     "the texts \"%s\" and \"%s\" of the %s do not lie on top of each other",
                     text, other, screen);
            check(!overlap, what);
        }
    }
}

// The colour of a pixel of the screen.
//
// The code carries two colours in a small table of its own, so the pixel is
// read as the number of the colour and the table decides whether it is dark
// or light.
static bool pixelIsDark(lv_obj_t *canvas, int x, int y)
{
    lv_img_dsc_t *image = lv_canvas_get_img(canvas);

    if (image == NULL || image->header.cf != LV_IMG_CF_INDEXED_1BIT)
    {
        return false;
    }

    uint8_t *data = (uint8_t *)image->data;

    // The table of the colours comes first, two colours of four bytes.
    data += sizeof(lv_color32_t) * 2;

    uint8_t bit = x & 0x7;
    uint32_t row = ((image->header.w + 7) >> 3);
    uint32_t offset = row * y + (x >> 3);

    uint8_t index = (data[offset] & (1 << (7 - bit))) ? 1 : 0;

    // The first colour is the dark one.
    return index == 0;
}

// The code that is expected on the screen.
//
// The framework works out the shape of the code in a certain way, and the
// test works out the same shape in the same way, so the two can be
// compared square by square.
typedef struct
{
    int size;       // The number of small squares on a side.
    int scale;      // The number of pixels of one small square.
    int margin;     // The light margin around the code, in pixels.
    uint8_t *code;  // The squares of the code, one byte each.
} ExpectedCode;

// Works out the code that the framework draws for the given text.
//
// This follows the steps of the framework of the device, so the two codes
// can be compared.
static bool expectedCodeFor(const char *text, ExpectedCode *out)
{
    size_t textLen = strlen(text);

    int version = qrcodegen_getMinFitVersion(qrcodegen_Ecc_MEDIUM, textLen);

    if (version <= 0)
    {
        return false;
    }

    int modules = qrcodegen_version2size(version);
    int scale = UI_PROVISION_QR_SIZE / modules;

    if (scale <= 0)
    {
        return false;
    }

    // The framework makes the code bigger when there is room for it.
    int remain = UI_PROVISION_QR_SIZE % modules;
    int extend = remain / (scale << 2);

    if (extend != 0 && version < qrcodegen_VERSION_MAX)
    {
        version = (version + extend > qrcodegen_VERSION_MAX) ? qrcodegen_VERSION_MAX
                                                              : version + extend;
    }

    size_t room = qrcodegen_BUFFER_LEN_FOR_VERSION(version);

    uint8_t *scratch = (uint8_t *)malloc(room);
    uint8_t *code = (uint8_t *)malloc(room);

    if (scratch == NULL || code == NULL)
    {
        free(scratch);
        free(code);
        return false;
    }

    memcpy(scratch, text, textLen);

    bool ok = qrcodegen_encodeBinary(scratch, textLen, code,
                                     qrcodegen_Ecc_MEDIUM, version, version,
                                     qrcodegen_Mask_AUTO, true);

    free(scratch);

    if (!ok)
    {
        free(code);
        return false;
    }

    modules = qrcodegen_getSize(code);
    scale = UI_PROVISION_QR_SIZE / modules;
    int scaled = modules * scale;

    out->size = modules;
    out->scale = scale;
    out->margin = (UI_PROVISION_QR_SIZE - scaled) / 2;
    out->code = code;

    return true;
}

// The square of the code at the given place.
static bool expectedSquareIsDark(const ExpectedCode *code, int x, int y)
{
    return qrcodegen_getModule(code->code, x, y);
}

// Compares the code on the screen with the code that is expected.
//
// Every small square of the code is looked at, so a code that is turned
// around, has the wrong colours or is drawn in the wrong place is caught.
//
// The place of the code on the screen is given by the origin, which is
// the corner of the square the code is drawn in.
static void compareCode(lv_obj_t *canvas, const ExpectedCode *expected,
                        int originX, int originY)
{
    int wrong = 0;
    int firstWrongX = -1;
    int firstWrongY = -1;

    for (int y = 0; y < expected->size; y++)
    {
        for (int x = 0; x < expected->size; x++)
        {
            int px = originX + expected->margin + x * expected->scale;
            int py = originY + expected->margin + y * expected->scale;

            bool onScreen = pixelIsDark(canvas, px - originX, py - originY);
            bool wanted = expectedSquareIsDark(expected, x, y);

            if (onScreen != wanted)
            {
                if (wrong == 0)
                {
                    firstWrongX = x;
                    firstWrongY = y;
                }
                wrong++;
            }
        }
    }

    if (wrong != 0)
    {
        printf("  %d squares of the code are wrong, the first at %d,%d\n",
               wrong, firstWrongX, firstWrongY);
    }

    check(wrong == 0, "every square of the code is where it belongs");

    // The light margin around the code. A phone needs it to find the
    // edges of the code.
    int marginWrong = 0;

    for (int i = 0; i < expected->size; i++)
    {
        // Above and below the code.
        for (int x = expected->margin; x < expected->margin + expected->size * expected->scale; x++)
        {
            if (pixelIsDark(canvas, x, 0) ||
                pixelIsDark(canvas, x, expected->margin - 1) ||
                pixelIsDark(canvas, x, expected->margin + expected->size * expected->scale) ||
                pixelIsDark(canvas, x, UI_PROVISION_QR_SIZE - 1))
            {
                marginWrong++;
            }
        }

        // Left and right of the code.
        for (int y = expected->margin; y < expected->margin + expected->size * expected->scale; y++)
        {
            if (pixelIsDark(canvas, 0, y) ||
                pixelIsDark(canvas, expected->margin - 1, y) ||
                pixelIsDark(canvas, expected->margin + expected->size * expected->scale, y) ||
                pixelIsDark(canvas, UI_PROVISION_QR_SIZE - 1, y))
            {
                marginWrong++;
            }
        }
    }

    check(marginWrong == 0, "the code has a light margin all around it");
}

static void test_the_screen(void)
{
    printf("the screen of the provisioning portal\n");

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;

    ui_provision_open(false);

    check(ui_provision_is_open(), "the screen opens");

    lv_obj_t *overlay = lv_layer_top();
    check(overlay != NULL, "the screen is on the top layer");

    // Everything the user has to read is on the screen.
    check(harness_find_text(overlay, "xTouch setup") != NULL, "the screen says what it is");
    check(harness_find_text(overlay, "NETWORK") != NULL, "the screen names the network");
    check(harness_find_text(overlay, "XTouch-C2D3E4F5") != NULL, "the screen shows the name of the network");
    check(harness_find_text(overlay, "PASSWORD") != NULL, "the screen names the password");
    check(harness_find_text(overlay, "K7M2P9QR") != NULL, "the screen shows the password");
    check(harness_find_text(overlay, "THEN OPEN") != NULL, "the screen says what to do next");
    check(harness_find_text(overlay, "192.168.4.1") != NULL, "the screen shows the address of the portal");
    check(harness_find_text(overlay, "https://192.168.4.1/") != NULL, "the screen shows the address with the scheme");
    check(harness_find_text(overlay, "Waiting for the phone...") != NULL, "the screen says what it is waiting for");

    // The code that joins the network. The code is a canvas of its own
    // kind, so the whole family of canvases is looked at.
    lv_obj_t *code = findByClass(overlay, &lv_canvas_class);

    check(code != NULL, "the screen carries the code that joins the network");

    // The code that is expected on the screen.
    const char *payload = "WIFI:T:WPA;S:XTouch-C2D3E4F5;P:K7M2P9QR;;";
    ExpectedCode expected;

    expected.code = NULL;

    check(expectedCodeFor(payload, &expected),
          "the network fits in a code");

    if (code != NULL)
    {
        lv_area_t area;
        areaOf(code, &area);

        check(area.x2 - area.x1 + 1 == 140, "the code has the expected width");
        check(area.y2 - area.y1 + 1 == 140, "the code has the expected height");
        check(area.x1 >= 0 && area.y1 >= 0 && area.x2 < 320 && area.y2 < 240,
              "the code stands on the screen");

        // The code has to carry exactly the network of the device.
        if (expected.code != NULL)
        {
            printf("  the code has %d squares of %d pixels\n",
                   expected.size, expected.scale);

            lv_area_t area;
            areaOf(code, &area);

            compareCode(code, &expected, area.x1, area.y1);
        }

        // The code is not empty and not all dark.
        int dark = 0;
        int light = 0;

        for (int y = 0; y < 140; y += 2)
        {
            for (int x = 0; x < 140; x += 2)
            {
                if (pixelIsDark(code, x, y))
                {
                    dark++;
                }
                else
                {
                    light++;
                }
            }
        }

        check(dark > 100, "the code has dark parts");
        check(light > 100, "the code has light parts");
    }

    // The memory the screen needs. The pool of the framework counts
    // everything, so there is nothing to add.
    size_t total = harness_memory_used();

    printf("  the screen uses %u bytes of the %u bytes of memory\n",
           (unsigned int)total, (unsigned int)uiMemory());

    check(total < uiMemory(), "the screen fits in the memory of the device");

    // Nothing hangs over the edge and nothing lies on top of anything else.
    LabelEntry labels[MAX_LABELS];
    int count = collectLabels(overlay, labels, 0);

    // The screen has to be drawn before the text can be looked at.
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    for (int i = 0; i < count; i++)
    {
        char what[200];

        snprintf(what, sizeof(what), "the text \"%s\" stands on the screen",
                 labels[i].text ? labels[i].text : "");

        check(labels[i].area.x1 >= 0 && labels[i].area.y1 >= 0 &&
                  labels[i].area.x2 < 320 && labels[i].area.y2 < 240,
              what);

        // The text has to fit its own box, otherwise it is cut off.
        lv_point_t size;
        lv_txt_get_size(&size, labels[i].text, lv_obj_get_style_text_font(labels[i].object, LV_PART_MAIN),
                        lv_obj_get_style_text_letter_space(labels[i].object, LV_PART_MAIN),
                        lv_obj_get_style_text_line_space(labels[i].object, LV_PART_MAIN),
                        LV_COORD_MAX, LV_TEXT_FLAG_NONE);

        snprintf(what, sizeof(what), "the text \"%s\" fits its box", labels[i].text ? labels[i].text : "");
        check(size.x <= (labels[i].area.x2 - labels[i].area.x1 + 1), what);

        snprintf(what, sizeof(what), "the text \"%s\" fits the height of its box", labels[i].text ? labels[i].text : "");
        check(size.y <= (labels[i].area.y2 - labels[i].area.y1 + 1), what);

        printf("  the text \"%s\" is %d by %d pixels at %d,%d\n",
               labels[i].text ? labels[i].text : "", size.x, size.y,
               labels[i].area.x1, labels[i].area.y1);

        // The text has to be really on the screen: an object can be there
        // and still be hidden behind something else. A text that is hidden
        // on purpose is left out.
        if (!lv_obj_has_flag(labels[i].object, LV_OBJ_FLAG_HIDDEN))
        {
            lv_area_t text;
            text.x1 = labels[i].area.x1;
            text.y1 = labels[i].area.y1;
            text.x2 = labels[i].area.x1 + size.x - 1;
            text.y2 = labels[i].area.y1 + size.y - 1;

            int painted = harness_count_different(&text, lv_color_hex(0x1c1c1e));

            snprintf(what, sizeof(what), "the text \"%s\" is really on the screen",
                     labels[i].text ? labels[i].text : "");

            check(painted > 0, what);
        }

        for (int j = i + 1; j < count; j++)
        {
            bool overlap = !(labels[i].area.x2 < labels[j].area.x1 ||
                             labels[j].area.x2 < labels[i].area.x1 ||
                             labels[i].area.y2 < labels[j].area.y1 ||
                             labels[j].area.y2 < labels[i].area.y1);

            snprintf(what, sizeof(what), "the texts \"%s\" and \"%s\" do not lie on top of each other",
                     labels[i].text ? labels[i].text : "", labels[j].text ? labels[j].text : "");

            check(!overlap, what);
        }
    }

    // The card the code stands on has to be light all around the code, so
    // a phone can find the edges of the code.
    //
    // Every pixel of the card is looked at: the ones that are not part of
    // the code have to be white.
    if (code != NULL && expected.code != NULL)
    {
        lv_area_t area;
        areaOf(code, &area);

        int codeLeft = area.x1 + expected.margin;
        int codeTop = area.y1 + expected.margin;
        int codeSide = expected.size * expected.scale;

        // The whole card, a little wider than the code.
        lv_area_t card;
        card.x1 = area.x1 - 12;
        card.y1 = area.y1 - 12;
        card.x2 = area.x2 + 12;
        card.y2 = area.y2 + 12;

        int notWhite = 0;
        int outside = 0;

        for (lv_coord_t y = card.y1; y <= card.y2; y++)
        {
            for (lv_coord_t x = card.x1; x <= card.x2; x++)
            {
                lv_color_t pixel;

                if (!harness_pixel(x, y, &pixel))
                {
                    continue;
                }

                // Is this pixel part of the code?
                bool inCode = x >= codeLeft && x < codeLeft + codeSide &&
                              y >= codeTop && y < codeTop + codeSide;

                if (inCode)
                {
                    continue;
                }

                outside++;

                // The light colour of the card.
                if (pixel.full != lv_color_hex(0xffffff).full)
                {
                    if (notWhite < 8)
                    {
                        printf("  the pixel %d,%d is %04x and not white\n",
                               x, y, pixel.full);
                    }
                    notWhite++;
                }
            }
        }

        printf("  %d pixels around the code are checked for the light margin\n", outside);

        check(notWhite == 0, "the code stands on a light card");
    }

    if (expected.code != NULL)
    {
        free(expected.code);
        expected.code = NULL;
    }

    harness_save("test/host/ui/out/provision-running.ppm");
}

// The screen when the device is on the network of the user.
//
// The device does not have to open a network of its own then: the phone is
// most likely on the same network, so the portal is on the address of the
// device there. The screen shows the network the device is on and the
// address of the page, and the code opens the page.
//
// The password of the network of the user is never on the screen: it is a
// secret of the user and anyone can look at the screen.
static void test_the_screen_on_the_network_of_the_user(void)
{
    printf("the screen on the network of the user\n");

    ui_provision_close();

    const char *savedUrl = harnessProvisionUrl;
    const char *savedNetwork = harnessProvisionNetwork;
    bool savedOnNetwork = harnessProvisionOnNetwork;

    harnessProvisionUrl = "https://192.168.1.50/";
    harnessProvisionNetwork = "The network of the user";
    harnessProvisionOnNetwork = true;

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(), "the screen opens on the network of the user");

    lv_obj_t *overlay = lv_layer_top();

    // The network the device is on is on the screen.
    check(harness_find_text(overlay, "NETWORK") != NULL, "the screen names the network");
    check(harness_find_text(overlay, "The network of the user") != NULL,
          "the screen shows the network the device is on");

    // The password of the network of the user is not on the screen.
    check(harness_find_text(overlay, "PASSWORD") == NULL,
          "the screen does not ask for a password");
    check(harness_find_text(overlay, "K7M2P9QR") == NULL,
          "the screen does not show a password");

    // The address of the page is on the screen, with and without the
    // scheme.
    check(harness_find_text(overlay, "PAGE") != NULL, "the screen names the page");
    check(harness_find_text(overlay, "192.168.1.50") != NULL, "the screen shows the address of the page");
    check(harness_find_text(overlay, "https://192.168.1.50/") != NULL,
          "the screen shows the address with the scheme");

    // The screen says what the user has to do.
    check(harness_find_text(overlay, "CONFIGURE") != NULL, "the screen says what to configure");
    check(harness_find_text(overlay, "IN THE BROWSER") != NULL, "the screen says where to configure");

    // The state of the portal is not about waiting for a phone any more.
    lv_timer_handler();
    check(harness_find_text(overlay, "The page is open.") != NULL,
          "the screen says that the page is open");

    // The code on the screen opens the page.
    lv_obj_t *code = findByClass(overlay, &lv_canvas_class);
    check(code != NULL, "the screen carries the code of the page");

    ExpectedCode expected;
    expected.code = NULL;

    check(expectedCodeFor("https://192.168.1.50/", &expected),
          "the address of the page fits in a code");

    if (code != NULL && expected.code != NULL)
    {
        lv_area_t area;
        areaOf(code, &area);

        compareCode(code, &expected, area.x1, area.y1);
    }

    harness_save("test/host/ui/out/provision-on-network.ppm");

    ui_provision_close();

    harnessProvisionUrl = savedUrl;
    harnessProvisionNetwork = savedNetwork;
    harnessProvisionOnNetwork = savedOnNetwork;

    // The screen is opened again in the state it was in before, so the
    // tests that come after find the screen they expect.
    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);
}

// The screen has to follow the network of the device.
//
// The device draws the screen of the setup as soon as the portal starts. The
// network of the device can be known a moment later than that: the radio can
// reach the network of the user while the screen is already on.
//
// When that happens the screen has to change with it: the code on the screen
// becomes the address of the page, and the name and the password of the
// network of the device go away. This is what the user sees when the device
// comes up on the network of the user: the screen that was drawn first is
// the wrong one.
static void test_the_screen_follows_the_network(void)
{
    printf("the screen follows the network of the device\n");

    ui_provision_close();

    const char *savedUrl = harnessProvisionUrl;
    const char *savedNetwork = harnessProvisionNetwork;
    bool savedOnNetwork = harnessProvisionOnNetwork;

    // The device has no network of the user yet: the screen shows the
    // network of the device and the code that joins it.
    harnessProvisionUrl = "https://192.168.4.1/";
    harnessProvisionNetwork = "XTouch-C2D3E4F5";
    harnessProvisionOnNetwork = false;

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(), "the screen opens");
    check(harness_find_text(lv_layer_top(), "THEN OPEN") != NULL,
          "the screen asks the phone to join a network first");
    check(harness_find_text(lv_layer_top(), "PASSWORD") != NULL,
          "the screen shows the password of the network of the device");

    // The device reaches the network of the user.
    harnessProvisionUrl = "https://192.168.0.83/";
    harnessProvisionNetwork = "HexRebuilt-WiFi";
    harnessProvisionOnNetwork = true;

    ui_provision_update();
    lv_timer_handler();

    lv_obj_t *overlay = lv_layer_top();

    // The screen is the one of the network of the user now.
    check(harness_find_text(overlay, "PAGE") != NULL,
          "the screen names the page when the device is on the network of the user");
    check(harness_find_text(overlay, "192.168.0.83") != NULL,
          "the screen shows the address of the page");
    check(harness_find_text(overlay, "https://192.168.0.83/") != NULL,
          "the screen shows the address with the scheme");
    check(harness_find_text(overlay, "CONFIGURE") != NULL,
          "the screen says what to configure");
    check(harness_find_text(overlay, "HexRebuilt-WiFi") != NULL,
          "the screen shows the network the device is on");

    // The password of the network of the device is not on the screen any
    // more, and the phone does not have to join a network first.
    check(harness_find_text(overlay, "PASSWORD") == NULL,
          "the screen does not ask for a password any more");
    check(harness_find_text(overlay, "K7M2P9QR") == NULL,
          "the password of the network of the device is gone");
    check(harness_find_text(overlay, "THEN OPEN") == NULL,
          "the screen does not ask the phone to join a network any more");

    // The code on the screen opens the page.
    lv_obj_t *code = findByClass(overlay, &lv_canvas_class);
    check(code != NULL, "the screen carries the code of the page");

    ExpectedCode expected;
    expected.code = NULL;

    check(expectedCodeFor("https://192.168.0.83/", &expected),
          "the address of the page fits in a code");

    if (code != NULL && expected.code != NULL)
    {
        lv_area_t area;
        areaOf(code, &area);

        compareCode(code, &expected, area.x1, area.y1);
    }

    // The screen has to be drawn before the picture of it is taken, so the
    // picture shows what the user would see.
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    harness_save("test/host/ui/out/provision-follows-network.ppm");

    // The screen stays as it is when the network does not change.
    lv_obj_t *before = findByClass(overlay, &lv_canvas_class);

    ui_provision_update();
    lv_timer_handler();

    check(findByClass(lv_layer_top(), &lv_canvas_class) == before,
          "the screen stays as it is when the network does not change");

    ui_provision_close();

    harnessProvisionUrl = savedUrl;
    harnessProvisionNetwork = savedNetwork;
    harnessProvisionOnNetwork = savedOnNetwork;

    // The screen is opened again in the state it was in before, so the
    // tests that come after find the screen they expect.
    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);
}

static void test_the_states(void)
{
    printf("the states of the portal\n");

    harnessProvisionState = XTOUCH_PROVISION_STARTING;
    ui_provision_update();
    check(harness_find_text(lv_layer_top(), "Preparing the portal...") != NULL,
          "the screen says the portal is being prepared");

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_update();
    check(harness_find_text(lv_layer_top(), "Waiting for the phone...") != NULL,
          "the screen says the portal is waiting");

    harnessProvisionState = XTOUCH_PROVISION_SAVED;
    ui_provision_update();
    check(harness_find_text(lv_layer_top(), "Saved. The device restarts.") != NULL,
          "the screen says the settings were stored");

    harnessProvisionState = XTOUCH_PROVISION_FAILED;
    harnessProvisionMessage = "The access point could not be opened.";
    ui_provision_update();
    check(harness_find_text(lv_layer_top(), "The access point could not be opened.") != NULL,
          "the screen says why the portal could not be opened");

    // The button to try again only shows when something went wrong.
    lv_obj_t *retry = findByText(lv_layer_top(), "RETRY");

    check(retry != NULL, "the screen has a button to try again");
    check(retry != NULL && !lv_obj_has_flag(retry, LV_OBJ_FLAG_HIDDEN),
          "the button to try again shows when the portal did not open");

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_update();
    check(retry != NULL && lv_obj_has_flag(retry, LV_OBJ_FLAG_HIDDEN),
          "the button to try again goes away when the portal is up");

    // A very long message has to fit the bar at the bottom.
    harnessProvisionState = XTOUCH_PROVISION_FAILED;
    harnessProvisionMessage = "The access point could not be opened because the memory of the device is full.";
    ui_provision_update();

    lv_obj_t *status = findByText(lv_layer_top(), "because the memory");

    check(status != NULL, "the screen shows a long reason");

    if (status != NULL)
    {
        lv_area_t area;
        areaOf(status, &area);

        check(area.x2 < 320 && area.y2 < 240, "the long reason stays on the screen");
    }

    harnessProvisionMessage = "";
}

// The worst case: the user opens the portal from the settings screen.
//
// The portal takes the place of the screen it covers. The screen under it is
// not seen while the portal is there, and the memory of the device is small:
// the two of them do not fit in it together. The screen is therefore thrown
// away when the portal comes and built again when the portal goes.
static void test_over_the_settings_screen(void)
{
    printf("the portal over the settings screen\n");

    ui_provision_close();

    // The device throws the screen the user came from away and builds the
    // next one in its place. The harness does the same, so the screen is
    // built the way the device builds it.
    loadScreen(4);

    // The side bar belongs to the screen it is shown on. When it does not,
    // it hangs in the memory of a screen that is gone.
    check(lv_obj_get_parent(ui_sidebarComponent) == ui_settingsScreen,
          "the side bar belongs to the settings screen");

    lv_timer_handler();

    size_t settings = harness_memory_used();

    printf("  the settings screen uses %u bytes\n", (unsigned int)settings);

    // The settings screen itself has to be whole, so the picture of it is
    // kept to look at.
    lv_refr_now(lv_disp_get_default());
    harness_save("test/host/ui/out/settings-screen.ppm");

    // The button that opens the portal has to be there.
    check(findByText(ui_settingsScreen, "Set up the network") != NULL,
          "the settings screen has the button that opens the portal");

    // The switch for the updates is only there when the build can actually
    // update itself over the air. A switch that could never work would be a
    // promise the device cannot keep.
    lv_obj_t *ota = findByText(ui_settingsScreen, "OTA Update");

#if XTOUCH_OTA_SUPPORTED
    check(ota != NULL && isReallyVisible(ota),
          "the settings screen offers the update the device can do");
#else
    check(ota == NULL || !isReallyVisible(ota),
          "the settings screen does not offer an update the device cannot do");
#endif

    // The portal opens on top of it.
    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(true);

    check(ui_provision_is_open(), "the portal opens over the settings screen");

    // The portal takes the place of the screen it covers.
    check(ui_settingsScreen == NULL, "the settings screen makes way for the portal");

    size_t total = harness_memory_used();

    printf("  the portal uses %u bytes of the %u bytes of memory\n",
           (unsigned int)total, (unsigned int)uiMemory());

    check(total < uiMemory(),
          "the portal fits in the memory of the device");

    // There has to be room left for the rest of the device to work.
    check(uiMemory() - total > 4096,
          "there is room left over for the rest of the device");

    // The portal is still readable on top of the settings screen.
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    lv_obj_t *overlay = lv_layer_top();
    lv_obj_t *name = findByText(overlay, "XTouch-C2D3E4F5");

    check(name != NULL, "the name of the network is still there");

    if (name != NULL)
    {
        lv_area_t area;
        areaOf(name, &area);

        int painted = harness_count_different(&area, lv_color_hex(0x1c1c1e));

        check(painted > 0, "the name of the network is really on the screen");
    }

    harness_save("test/host/ui/out/provision-over-settings.ppm");

    ui_provision_close();

    // The settings screen is built again, the way the user left it.
    check(ui_settingsScreen != NULL, "the settings screen is there again");
    check(findByText(ui_settingsScreen, "Set up the network") != NULL,
          "the settings screen is whole again");

    // It is thrown away, so the next part of the test starts with a clean
    // memory.
    forgetScreen(&ui_settingsScreen);
}

// The memory of the whole device.
//
// The user interface of the device has one pool of memory. Everything that
// is on the screen at the same time has to fit in it: the panels that live
// on the top layer for the whole time the device is on, the screen the user
// is looking at and the screen of the portal.
//
// When the pool is too small, the framework cannot make the objects it
// needs and the device falls over. The sizes are measured here, one after
// the other, and the room that is left is checked.
static void test_the_memory_of_the_device(void)
{
    printf("the memory of the device\n");

    harness_memory_report("the device starts");

    // The panels of the top layer. They are built when the device starts
    // and stay there until it is switched off.
    //
    // The harness has them already, so a second set is built here and
    // thrown away again. The size of a set is the same either way, and the
    // numbers below are the numbers of the device.
    size_t withPanels = harness_memory_used();

    lv_obj_t *confirm = ui_confirmPanel_create(lv_layer_top());
    lv_obj_add_flag(confirm, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *hms = ui_hmsPanel_create(lv_layer_top());
    lv_obj_add_flag(hms, LV_OBJ_FLAG_HIDDEN);

    lv_timer_handler();

    size_t permanent = harness_memory_used() - withPanels;

    // The second set goes away again, so it does not take the room of the
    // screens that are measured below.
    lv_obj_del(confirm);
    lv_obj_del(hms);
    lv_timer_handler();

    // What the framework itself takes before anything is shown.
    size_t baseline = withPanels - permanent;

    printf("  the framework itself uses %u bytes\n", (unsigned int)baseline);

    printf("  the panels of the top layer use %u bytes\n", (unsigned int)permanent);

    check(permanent < 8192, "the panels of the top layer leave room for a screen");

    // The screen of the home. It is the screen the device shows most of the
    // time.
    loadScreen(0);
    lv_timer_handler();

    size_t home = harness_memory_used() - baseline - permanent;

    printf("  the screen of the home uses %u bytes\n", (unsigned int)home);

    harness_memory_report("the screen of the home");

    forgetScreen(&ui_homeScreen);

    // The screen of the temperatures.
    loadScreen(1);
    lv_timer_handler();

    size_t temperature = harness_memory_used() - baseline - permanent;

    printf("  the screen of the temperatures uses %u bytes\n", (unsigned int)temperature);

    harness_memory_report("the screen of the temperatures");

    forgetScreen(&ui_temperatureScreen);

    // The screen of the controls.
    loadScreen(2);
    lv_timer_handler();

    size_t control = harness_memory_used() - baseline - permanent;

    printf("  the screen of the controls uses %u bytes\n", (unsigned int)control);

    harness_memory_report("the screen of the controls");

    forgetScreen(&ui_controlScreen);

    // The screen of the filament with the editor of the AMS on top of it.
    // It is the biggest screen of the device.
    loadScreen(3);
    lv_timer_handler();

    size_t filament = harness_memory_used() - baseline - permanent;

    printf("  the screen of the filament uses %u bytes\n", (unsigned int)filament);

    ui_amsEditor_open();
    lv_timer_handler();

    size_t withEditor = harness_memory_used() - baseline - permanent;

    printf("  the screen of the filament with the editor of the AMS uses %u bytes\n",
           (unsigned int)withEditor);

    check(withEditor < uiMemory(),
          "the screen of the filament with the editor of the AMS fits in the memory");

    // The editor is closed again, so the memory it took is free for the
    // next part of the test.
    ui_amsEditor_close();
    lv_timer_handler();

    size_t afterEditor = harness_memory_used();

    printf("  the screen of the filament without the editor uses %u bytes\n",
           (unsigned int)afterEditor);

    check(afterEditor <= filament + permanent + baseline + 256,
          "closing the editor of the AMS gives the memory back");

    // Opening and closing the editor again may not take more memory than
    // the first time. A screen that piles up memory runs the device out of
    // it after a few presses of the button.
    ui_amsEditor_open();
    lv_timer_handler();
    ui_amsEditor_close();
    lv_timer_handler();

    check(harness_memory_used() <= afterEditor + 256,
          "opening and closing the editor of the AMS does not pile up memory");

    forgetScreen(&ui_filamentScreen);

    // The portal is opened over the settings screen, so that is the worst
    // the device has to carry: the panels of the top layer, the screen of
    // the settings and the screen of the portal at the same time.
    ui_provision_close();

    loadScreen(4);
    lv_timer_handler();

    size_t settings = harness_memory_used() - baseline - permanent;

    printf("  the screen of the settings uses %u bytes\n", (unsigned int)settings);

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(true);
    lv_timer_handler();

    size_t worst = harness_memory_used();

    printf("  the worst the device has to carry uses %u bytes of the %u bytes of memory\n",
           (unsigned int)worst, (unsigned int)uiMemory());

    check(worst < uiMemory(),
          "the worst the device has to carry fits in the memory");

    // There has to be room left for the framework itself: the texts of the
    // screen that are drawn later and the little pieces of memory the
    // framework asks for while it draws.
    check(uiMemory() - worst >= 4096,
          "there is room left over for the framework while it draws");

    // The peak of the whole session has to fit as well.
    size_t peak = harness_memory_peak();

    printf("  the most the device has taken at the same time is %u bytes\n",
           (unsigned int)peak);

    check(peak < uiMemory(), "the most the device takes at the same time fits");

    ui_provision_close();
    forgetScreen(&ui_settingsScreen);

    lv_timer_handler();
}

// The screen when the memory of the device is nearly full.
//
// The framework cannot make the objects it needs when the pool is empty, and
// the device restarts itself over and over again. The screen has to notice
// that and step aside:
//
//   - with almost no room the screen is not opened at all,
//   - with room for the text but not for the code, the text is shown and
//     the code is left out.
//
// The user still gets the name and the password of the network, which is
// what is needed to join it.
static void test_when_the_memory_is_full(void)
{
    printf("the screen when the memory is full\n");

    ui_provision_close();

    // The room the screen needs for itself, without the code.
    size_t free = harness_memory_free();

    printf("  the pool has %u bytes left\n", (unsigned int)free);

    // The screen is not opened when there is almost nothing left. The
    // memory of the harness is taken away to bring the device to that edge.
    void *held = harness_memory_squeeze_to(512);

    printf("  the pool has %u bytes left now\n", (unsigned int)harness_memory_free());

    check(held != NULL, "the memory of the harness is taken away");

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(!ui_provision_is_open(),
          "the screen does not open when there is no room for it");

    // The memory is given back, so the rest of the test has room again.
    harness_memory_release(held);

    // Now there is room for the text of the screen, but not for the code.
    // The code needs about three kilobytes on top of the text, so the room
    // is taken away up to that point.
    held = harness_memory_squeeze_to(7000);

    check(held != NULL, "the memory of the harness is taken away again");

    printf("  the pool has %u bytes left now\n", (unsigned int)harness_memory_free());

    size_t before = harness_memory_used();

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(),
          "the screen opens when there is room for the text");

    printf("  the screen without the code uses %u bytes\n",
           (unsigned int)(harness_memory_used() - before));

    lv_obj_t *overlay = lv_layer_top();

    // The name and the password are what the user needs, so they have to be
    // there.
    check(harness_find_text(overlay, "XTouch-C2D3E4F5") != NULL,
          "the name of the network is shown without the code");
    check(harness_find_text(overlay, "K7M2P9QR") != NULL,
          "the password is shown without the code");

    // The code is left out, because there is no room for it.
    check(findByClass(overlay, &lv_canvas_class) == NULL,
          "the code is left out when there is no room for it");

    // Nothing lies on top of anything else and nothing hangs over the edge.
    LabelEntry labels[MAX_LABELS];
    int count = collectLabels(overlay, labels, 0);

    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    for (int i = 0; i < count; i++)
    {
        char what[200];

        snprintf(what, sizeof(what), "the text \"%s\" stands on the screen",
                 labels[i].text ? labels[i].text : "");

        check(labels[i].area.x1 >= 0 && labels[i].area.y1 >= 0 &&
                  labels[i].area.x2 < 320 && labels[i].area.y2 < 240,
              what);

        for (int j = i + 1; j < count; j++)
        {
            bool overlap = !(labels[i].area.x2 < labels[j].area.x1 ||
                             labels[j].area.x2 < labels[i].area.x1 ||
                             labels[i].area.y2 < labels[j].area.y1 ||
                             labels[j].area.y2 < labels[i].area.y1);

            snprintf(what, sizeof(what), "the texts \"%s\" and \"%s\" do not lie on top of each other",
                     labels[i].text ? labels[i].text : "", labels[j].text ? labels[j].text : "");

            check(!overlap, what);
        }
    }

    harness_save("test/host/ui/out/provision-no-code.ppm");

    ui_provision_close();

    // The memory is given back, so the screen opens normally again.
    harness_memory_release(held);

    ui_provision_open(false);

    check(ui_provision_is_open(), "the screen opens again when there is room");
    check(findByClass(lv_layer_top(), &lv_canvas_class) != NULL,
          "the code is back when there is room for it");

    ui_provision_close();
}

// A name or a password that does not fit.
//
// The name and the password of the network are built by the device, so they
// have the length the device gives them. A phone that has been set up by
// hand may have a longer name, and the screen still has to be readable.
static void test_a_long_name(void)
{
    printf("a long name of the network\n");

    ui_provision_close();

    const char *savedSsid = harnessProvisionSsid;
    const char *savedPassword = harnessProvisionPassword;

    harnessProvisionSsid = "XTouch-12345678-THE-LONG-NAME-OF-THE-NETWORK";
    harnessProvisionPassword = "THE-LONG-PASSWORD-OF-THE-NETWORK-0123456789";

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(), "the screen opens with a long name");

    lv_obj_t *overlay = lv_layer_top();

    LabelEntry labels[MAX_LABELS];
    int count = collectLabels(overlay, labels, 0);

    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    for (int i = 0; i < count; i++)
    {
        char what[220];

        snprintf(what, sizeof(what), "the text \"%s\" stands on the screen",
                 labels[i].text ? labels[i].text : "");

        check(labels[i].area.x1 >= 0 && labels[i].area.y1 >= 0 &&
                  labels[i].area.x2 < 320 && labels[i].area.y2 < 240,
              what);

        // The text stays on one line, so it cannot grow over the line
        // below it.
        snprintf(what, sizeof(what), "the text \"%s\" stays on one line",
                 labels[i].text ? labels[i].text : "");

        check(labels[i].area.y2 - labels[i].area.y1 + 1 <= 24, what);

        for (int j = i + 1; j < count; j++)
        {
            bool overlap = !(labels[i].area.x2 < labels[j].area.x1 ||
                             labels[j].area.x2 < labels[i].area.x1 ||
                             labels[i].area.y2 < labels[j].area.y1 ||
                             labels[j].area.y2 < labels[i].area.y1);

            snprintf(what, sizeof(what), "the texts \"%s\" and \"%s\" do not lie on top of each other",
                     labels[i].text ? labels[i].text : "", labels[j].text ? labels[j].text : "");

            check(!overlap, what);
        }
    }

    harness_save("test/host/ui/out/provision-long-name.ppm");

    ui_provision_close();

    harnessProvisionSsid = savedSsid;
    harnessProvisionPassword = savedPassword;
}

static void test_closing(void)
{
    printf("closing the screen\n");

    size_t before = harness_memory_used();

    ui_provision_close();
    check(!ui_provision_is_open(), "the screen closes");

    size_t after = harness_memory_used();
    check(after <= before, "closing the screen gives the memory back");

    // Opening it again does not pile up screens.
    ui_provision_open(false);
    ui_provision_open(false);
    check(ui_provision_is_open(), "the screen opens again");

    size_t once = harness_memory_used();
    ui_provision_close();
    ui_provision_open(false);
    size_t twice = harness_memory_used();

    printf("  the panel uses %d bytes and %d bytes when it opens again\n", (int)once, (int)twice);

    // The memory of the pool is not a number that stays the same: the
    // framework breaks the pool into pieces as the objects come and go, and
    // the pieces are not always the same size. The room that is left is
    // therefore allowed to move a little, and a screen that piles up would
    // grow by thousands of bytes and not by dozens.
    check(twice <= once + 256, "opening the screen again does not pile up memory");

    ui_provision_close();

    // The user closes the screen with the mark in the corner.
    ui_provision_open(true);
    check(ui_provision_is_open(), "the screen opens with a mark to close it");

    lv_obj_t *mark = harness_find_text(lv_layer_top(), "X");
    check(mark != NULL, "there is a mark to close the screen");

    if (mark != NULL)
    {
        lv_event_send(mark, LV_EVENT_CLICKED, NULL);
        check(!ui_provision_is_open(), "the mark closes the screen");
    }

    ui_provision_close();
}

// The portal when the device starts.
//
// The device opens the portal when it has no network. At that moment the
// screen of the introduction is still showing, because the device has not
// gone to the home yet. This is the one moment the user has to join the
// network of the device, so the code of the network has to be there.
static void test_the_portal_at_the_start_of_the_device(void)
{
    printf("the portal at the start of the device\n");

    ui_provision_close();

    // The device shows the screen of the introduction when it wakes up. The
    // screen it had before is gone: the device has just started.
    lv_obj_t *empty = throwTheScreenAway();

    loadScreen(-1);
    lv_timer_handler();

    // The empty screen has done its work: the screen of the introduction is
    // on the screen now.
    ui_screen_throw_away(empty);

    size_t intro = harness_memory_used();

    printf("  the screen of the introduction uses %u bytes\n", (unsigned int)intro);

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(), "the portal opens over the screen of the introduction");

    // The screen of the introduction is not thrown away: the device is still
    // waking up, and the text of that screen is still being written.
    check(introScreen != NULL, "the screen of the introduction is still there");

    // The code is the whole point of the screen when the device starts.
    check(findByClass(lv_layer_top(), &lv_canvas_class) != NULL,
          "the code of the network is there when the device starts");

    size_t total = harness_memory_used();

    printf("  both together use %u bytes of the %u bytes of memory\n",
           (unsigned int)total, (unsigned int)uiMemory());

    check(total < uiMemory(),
          "the portal and the screen of the introduction fit in the memory of the device");

    harness_save("test/host/ui/out/provision-startup.ppm");

    ui_provision_close();
    forgetScreen(&introScreen);
}

// The room the library that draws the code needs while it draws.
//
// This is the calculation the library itself does when it draws a code of
// 140 pixels: it takes the smallest version that holds the text and adds
// one when the code does not fill the picture well. The room of the screen
// has to cover it, or the device falls over exactly when the memory is
// short.
static size_t libraryRoomFor(size_t payloadLen)
{
    int version = qrcodegen_getMinFitVersion(qrcodegen_Ecc_MEDIUM, payloadLen);

    if (version < 0)
    {
        return 0;
    }

    int squares = qrcodegen_version2size(version);
    int scale = UI_PROVISION_QR_SIZE / squares;
    int remain = UI_PROVISION_QR_SIZE % squares;

    if (scale > 0)
    {
        version += remain / (scale << 2);
    }

    if (version > qrcodegen_VERSION_MAX)
    {
        version = qrcodegen_VERSION_MAX;
    }

    return 2 * (size_t)qrcodegen_BUFFER_LEN_FOR_VERSION(version);
}

// The room the code of the network needs.
//
// The code is the biggest thing on the screen. The screen measures the room
// that is left before it draws the code, because the framework falls over
// when it cannot make the object it needs.
//
// Two things are checked here:
//
//   - the code has to be smaller than the room the screen keeps for it,
//     otherwise the device falls over exactly when the memory is short,
//   - the device has to survive every step between "there is room for the
//     code" and "there is no room for anything".
static void test_the_room_the_code_needs(void)
{
    printf("the room the code of the network needs\n");

    ui_provision_close();

    // The cost of the screen without the code.
    //
    // The memory is taken away until there is room for the text of the
    // screen but not for the code, so the code is left out.
    void *held = harness_memory_squeeze_to(7000);

    check(held != NULL, "the memory of the harness is taken away");

    size_t before = harness_memory_used();

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    size_t withoutCode = harness_memory_used() - before;

    check(ui_provision_is_open(), "the screen opens without the code");
    check(findByClass(lv_layer_top(), &lv_canvas_class) == NULL,
          "the code is left out when there is no room for it");

    printf("  the screen without the code uses %u bytes\n", (unsigned int)withoutCode);

    ui_provision_close();
    harness_memory_release(held);

    // The cost of the screen with the code.
    held = harness_memory_squeeze_to(20000);

    check(held != NULL, "the memory of the harness is taken away again");

    before = harness_memory_used();

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    size_t withCode = harness_memory_used() - before;

    check(findByClass(lv_layer_top(), &lv_canvas_class) != NULL,
          "the code is there when there is room for it");

    printf("  the screen with the code uses %u bytes\n", (unsigned int)withCode);

    ui_provision_close();
    harness_memory_release(held);

    // The room the screen keeps for the code.
    size_t code = withCode > withoutCode ? withCode - withoutCode : 0;

    printf("  the code of the network uses %u bytes\n", (unsigned int)code);

    // The screen keeps 4096 bytes for the code. When the code needs more
    // than that, the device falls over at the very moment it has the least
    // memory, which is the moment the guard is there to protect it.
    check(code > 0, "the code of the network takes memory of its own");
    check(code <= 4096 - 256,
          "the code of the network fits in the room the screen keeps for it");

    // The room the screen keeps has to cover the work of the library for
    // every text the device can show.
    //
    // The device shows the network of its own, which is short. A phone that
    // has been set up by hand may have a longer name, and the screen still
    // has to be safe. Every length between one byte and the longest text
    // the device can carry is walked through.
    for (size_t length = 1; length <= 256; length++)
    {
        size_t needed = code + libraryRoomFor(length);
        size_t room = ui_provision_code_room(length);

        if (room < needed)
        {
            printf("  a text of %u bytes needs %u bytes, the screen keeps %u bytes\n",
                   (unsigned int)length, (unsigned int)needed, (unsigned int)room);

            check(false, "the room the screen keeps covers the work of the library");
        }

        // The room may not be wastefully large either: a room that is too
        // big leaves the code out when it would have fitted.
        if (room > needed + 1024)
        {
            printf("  a text of %u bytes needs %u bytes, the screen keeps %u bytes\n",
                   (unsigned int)length, (unsigned int)needed, (unsigned int)room);

            check(false, "the room the screen keeps is not wastefully large");
        }
    }

    check(true, "the room the screen keeps covers the work of the library");
    check(true, "the room the screen keeps is not wastefully large");

    // The edge of the memory.
    //
    // The device is walked through every step between a pool that is full
    // and a pool that is empty. The device may not fall over at any step:
    // the screen either opens or it stays closed.
    //
    // The walk is made twice: once with the network of the device and once
    // with a name that is much longer, because a longer text needs a code
    // with more squares and more room to draw it.
    const char *savedSsid = harnessProvisionSsid;
    const char *savedPassword = harnessProvisionPassword;

    static const char *const names[] = {
        "XTouch-C2D3E4F5",
        "XTouch-12345678-THE-LONG-NAME-OF-THE-NETWORK",
    };

    static const char *const passwords[] = {
        "K7M2P9QR",
        "THE-LONG-PASSWORD-OF-THE-NETWORK-0123456789",
    };

    for (int walk = 0; walk < 2; walk++)
    {
        harnessProvisionSsid = names[walk];
        harnessProvisionPassword = passwords[walk];

        bool openedSomewhere = false;
        bool codeSomewhere = false;

        for (size_t room = 5500; room <= 14000; room += 128)
        {
            void *edge = harness_memory_squeeze_to(room);

            if (edge == NULL)
            {
                // The pool is so full that the harness cannot even hold on
                // to the memory it wants to take away. The device is at its
                // edge and the rest of the walk is not needed.
                break;
            }

            size_t free = harness_memory_free();

            harnessProvisionState = XTOUCH_PROVISION_RUNNING;
            ui_provision_open(false);

            bool opened = ui_provision_is_open();
            bool hasCode = opened && findByClass(lv_layer_top(), &lv_canvas_class) != NULL;

            if (opened)
            {
                openedSomewhere = true;

                // The screen may only open when there was room for it.
                check(free >= 6144,
                      "the screen only opens when there is room for it");
            }
            else
            {
                check(free < 6144,
                      "the screen stays closed when there is no room for it");
            }

            if (hasCode)
            {
                codeSomewhere = true;
            }

            ui_provision_close();
            harness_memory_release(edge);
        }

        check(openedSomewhere, "the screen opens when there is room for it");
        check(codeSomewhere, "the code of the network is drawn when there is room for it");
    }

    harnessProvisionSsid = savedSsid;
    harnessProvisionPassword = savedPassword;

    // The device may not take more memory than it has, not even while it
    // draws the screen.
    check(harness_memory_peak() < uiMemory(),
          "the device does not take more memory than it has while it draws");
}

// A screen that is opened and closed many times.
//
// The user opens the portal from the settings screen and closes it again
// when the network is there. A screen that piles up memory runs the device
// out of it after a few presses of the button.
static void test_opening_and_closing_many_times(void)
{
    printf("opening and closing the screen many times\n");

    ui_provision_close();

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);
    lv_timer_handler();

    size_t once = harness_memory_used();

    for (int i = 0; i < 50; i++)
    {
        ui_provision_close();
        ui_provision_open(false);
        lv_timer_handler();
    }

    size_t many = harness_memory_used();

    printf("  the screen takes %u bytes, after fifty times %u bytes\n",
           (unsigned int)once, (unsigned int)many);

    check(many <= once + 64, "fifty times opening the screen does not pile up memory");

    ui_provision_close();

    size_t closed = harness_memory_used();

    check(closed < many, "closing the screen gives the memory back");
}

// A device whose portal has not started yet.
//
// The name of the network of the device and its password are made from the
// number of the chip, so the device knows them at any time. The screen of
// the setup has to come up even when the portal has not started: the screen
// is shown when something is wrong, and a device that is set up can be
// wrong as well.
static void test_without_a_network(void)
{
    printf("the screen without a network\n");

    ui_provision_close();

    const char *savedSsid = harnessProvisionSsid;

    harnessProvisionSsid = "";
    ui_provision_open(false);

    check(ui_provision_is_open(),
          "the screen opens even when the portal has not started");

    // The name of the network of the device is on the screen, so the phone
    // can join it.
    check(findByText(lv_layer_top(), "XTouch-C2D3E4F5") != NULL,
          "the screen shows the name of the network of the device");

    // The screen is closed, so there is nothing to change.
    harnessProvisionState = XTOUCH_PROVISION_FAILED;
    ui_provision_update();

    check(ui_provision_is_open(),
          "the screen stays open when the state of the portal is changed");

    harnessProvisionSsid = savedSsid;

    // The screen opens again when the device knows who it is.
    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(), "the screen opens when the device knows who it is");

    ui_provision_close();
}

// The account of the user, and the printer the device watches.
//
// The account is set in the portal, so the screen of the settings only shows
// which printer the device watches. Without an account there is nothing to
// show, and the row is not there at all.
static void test_the_cloud_of_the_device(void)
{
    printf("the cloud of the device\n");

    // Without an account the row of the cloud is not on the screen.
    loadScreen(4);
    lv_timer_handler();

    lv_obj_t *hidden = findByText(ui_settingsScreen, "No printer in the account");
    check(hidden == NULL || !isReallyVisible(hidden),
          "the row of the cloud is not shown without an account");

    // With an account the row shows the printer the device watches.
    strcpy(xTouchConfig.xTouchCloudEmail, "user@example.org");
    harnessCloudPaired = true;
    strcpy(harnessCloudName, "Printer of the user");

    forgetScreen(&ui_settingsScreen);

    loadScreen(4);
    lv_timer_handler();

    lv_obj_t *paired = findByText(ui_settingsScreen, "Printer of the user");
    check(paired != NULL && isReallyVisible(paired),
          "the settings screen shows the printer of the account");

    // The text of the row has to fit in the row: a name that is too long
    // goes on the next line, not over the edge of the screen. The row is at
    // the bottom of the list of the settings, so the user scrolls to it.
    strcpy(harnessCloudName, "A printer with a very long name indeed");

    forgetScreen(&ui_settingsScreen);

    loadScreen(4);
    lv_timer_handler();

    lv_obj_t *longName = findByText(ui_settingsScreen, "A printer with a very long name indeed");
    check(longName != NULL, "the long name of the printer is on the screen");

    if (longName != NULL)
    {
        // The row is the last one of the list, so it is under the edge of
        // the screen until the user scrolls down. The scroll of the list is
        // moved so that the row comes into view.
        lv_obj_scroll_to_view_recursive(longName, LV_ANIM_OFF);
        lv_timer_handler();

        lv_area_t area;
        areaOf(longName, &area);

        check(area.x1 >= 0 && area.x2 < 320,
              "the name of the printer is on the screen from left to right");
        check(area.y1 >= 0 && area.y2 < 240,
              "the name of the printer is on the screen from top to bottom");
    }

    lv_refr_now(lv_disp_get_default());
    harness_save("test/host/ui/out/settings-cloud-row.ppm");

    // The device is put back the way it was, so the other tests are not
    // troubled by the account.
    xTouchConfig.xTouchCloudEmail[0] = '\0';
    harnessCloudPaired = false;
    harnessCloudName[0] = '\0';

    forgetScreen(&ui_settingsScreen);
}

// The choice of the source of the status.
//
// Five sources have to fit on the screen of 2.8 inches: the printer itself,
// Bambuddy over MQTT, Bambuddy over REST, a Home Assistant feed and the
// Bambu Cloud. The choice is in the editor of the AMS, under STS.
static void test_the_choice_of_the_source(void)
{
    printf("the choice of the source of the status\n");

    loadScreen(3);
    lv_timer_handler();

    ui_amsEditor_open();
    lv_timer_handler();

    // The editor of the AMS is on the top layer of the screen, so that is
    // where the button of the source is.
    lv_obj_t *status = findByText(lv_layer_top(), "STS");
    check(status != NULL, "the editor of the AMS has the button of the source");

    // The button is pressed, the way the user presses it.
    pressButton(lv_layer_top(), "STS");

    // All five sources are offered.
    const char *names[] = {"PRINTER", "BAM MQTT", "BAM REST", "HA MQTT", "CLOUD"};

    for (int i = 0; i < 5; i++)
    {
        lv_obj_t *chip = findByText(lv_layer_top(), names[i]);
        check(chip != NULL && isReallyVisible(chip), "the source is offered");

        if (chip != NULL)
        {
            lv_area_t area;
            areaOf(chip, &area);

            check(area.x1 >= 0 && area.x2 < 320,
                  "the source is on the screen from left to right");
            check(area.y1 >= 0 && area.y2 < 240,
                  "the source is on the screen from top to bottom");
        }
    }

    // The cloud is chosen: the account and the printer are not typed on the
    // small screen, so the screen says where that happens.
    xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_BAMBU_CLOUD;

    pressButton(lv_layer_top(), "STS");

    lv_obj_t *hint = findByText(lv_layer_top(), "NO PRINTER IN THE ACCOUNT");
    check(hint != NULL && isReallyVisible(hint),
          "the screen says that the printer of the account is not set");

    // With a printer of the account the screen names it.
    harnessCloudPaired = true;
    strcpy(harnessCloudName, "Printer of the user");

    pressButton(lv_layer_top(), "STS");

    lv_obj_t *named = findByText(lv_layer_top(), "PRINTER: Printer of the user");
    check(named != NULL && isReallyVisible(named),
          "the screen names the printer of the account");

    // The name of the printer can be longer than the screen: the text goes
    // on the next line then.
    strcpy(harnessCloudName, "A printer with a very long name indeed");

    pressButton(lv_layer_top(), "STS");

    lv_obj_t *longName = findByText(lv_layer_top(), "A printer with a very long name indeed");
    check(longName != NULL && isReallyVisible(longName),
          "the long name of the printer is on the screen");

    if (longName != NULL)
    {
        // The name takes two lines then, so the list of the editor is
        // scrolled down a little to show it whole.
        lv_obj_scroll_to_view_recursive(longName, LV_ANIM_OFF);
        lv_timer_handler();

        lv_area_t area;
        areaOf(longName, &area);

        check(area.x1 >= 0 && area.x2 < 320,
              "the long name is on the screen from left to right");
        check(area.y1 >= 0 && area.y2 < 240,
              "the long name is on the screen from top to bottom");
    }

    lv_refr_now(lv_disp_get_default());
    harness_save("test/host/ui/out/ams-status-cloud.ppm");

    // The device is put back the way it was.
    xTouchConfig.xTouchDataSource = XTOUCH_DATASOURCE_PRINTER;
    harnessCloudPaired = false;
    harnessCloudName[0] = '\0';

    ui_amsEditor_close();
    lv_timer_handler();

    forgetScreen(&ui_filamentScreen);
}

// The choice of the material of a slot.
//
// This is the heart of the editor of the AMS: the user picks the spool of a
// slot of an AMS or of the external spool, and the device tells the printer
// what is in it. The spools of the account of the user are in the list too,
// with a name that can be longer than the row it stands in.
static void test_the_choice_of_the_material(void)
{
    printf("the choice of the material\n");

    // The library of the materials is the one of the device.
    xtouch_materials_init();

    // A spool of the account of the user, with a name that is longer than
    // the row it stands in.
    xtouch_materials_add("GFLR1", "PLA SILK", "Bambu PLA Silk Galaxy Black",
                         "000000FF", 190, 230, 2, XTOUCH_MATERIAL_SOURCE_REMOTE);

    // The printer has two units of AMS and an external spool.
    memset(&bambuStatus, 0, sizeof(bambuStatus));

    bambuStatus.ams_unit_count = 2;

    for (int unit = 0; unit < 2; unit++)
    {
        XTouchAmsUnit *amsUnit = &bambuStatus.ams_units[unit];
        amsUnit->id = unit;
        amsUnit->exist = true;
        amsUnit->humidity = 40 + unit * 5;
        amsUnit->temp = 24.0f + unit;

        for (int tray = 0; tray < XTOUCH_AMS_MAX_TRAYS; tray++)
        {
            XTouchAmsTray *amsTray = &amsUnit->trays[tray];
            amsTray->id = tray;
            amsTray->ams_id = unit;
            amsTray->nozzle_temp_min = 190;
            amsTray->nozzle_temp_max = 230;
        }
    }

    // The first unit: a spool of PLA, one with a long name of material, an
    // empty slot and a spool of PETG.
    XTouchAmsUnit *first = &bambuStatus.ams_units[0];

    first->trays[0].exist = true;
    first->trays[0].remain = 80;
    strcpy(first->trays[0].tray_type, "PLA");
    strcpy(first->trays[0].tray_color, "0000FFFF");
    strcpy(first->trays[0].tray_info_idx, "GFL99");

    first->trays[1].exist = true;
    first->trays[1].remain = 65;
    // The kind of the material of the printer is cut to eleven letters, so
    // this is the longest one the device ever sees.
    strcpy(first->trays[1].tray_type, "PLA HIGH SP");
    strcpy(first->trays[1].tray_color, "FF0000FF");
    strcpy(first->trays[1].tray_info_idx, "GFL95");

    first->trays[3].exist = true;
    first->trays[3].remain = 40;
    strcpy(first->trays[3].tray_type, "PETG");
    strcpy(first->trays[3].tray_color, "00FF00FF");
    strcpy(first->trays[3].tray_info_idx, "GFG99");

    // The external spool.
    bambuStatus.vt_tray_count = 1;
    XTouchAmsTray *external = &bambuStatus.vt_tray[0];
    external->id = 0;
    external->ams_id = 255;
    external->exist = true;
    external->remain = 45;
    external->nozzle_temp_min = 240;
    external->nozzle_temp_max = 270;
    strcpy(external->tray_type, "ABS");
    strcpy(external->tray_color, "FFFFFFFF");
    strcpy(external->tray_info_idx, "GFB99");

    loadScreen(3);
    lv_timer_handler();
    memoryMark("the filament screen");

    ui_amsEditor_forget_refusals();
    ui_amsEditor_open();
    lv_timer_handler();
    memoryMark("the editor, manager");

    // The refusals of the editor say whether a cut screen is the memory of
    // the screen or the layout: no refusals and a cut screen is the layout;
    // refusals and a cut screen is the memory.
    printf("  the editor of the AMS refused %u objects, the memory of the screen\n",
           (unsigned int)ui_amsEditor_refusals());

    // The first unit of the AMS is on the screen, with the humidity and the
    // temperature of the unit.
    check(findByText(lv_layer_top(), "AMS 1") != NULL,
          "the editor of the AMS shows the first unit");
    check(findByText(lv_layer_top(), "40% RH") != NULL,
          "the editor of the AMS shows the humidity of the unit");

    // There are two units and an external spool, so three pages.
    check(findByText(lv_layer_top(), "1/3") != NULL,
          "the editor of the AMS counts the pages of the units");

    // The slots of the unit are on the screen. The number of the slot and
    // the kind of the material stand on lines of their own.
    check(findExactText(lv_layer_top(), "1") != NULL, "the number of the first slot is on the screen");
    check(findExactText(lv_layer_top(), "PLA") != NULL, "the kind of the first slot is on the screen");
    // The kind of the material of the printer is cut to the room of the
    // tile, so the user sees that it is cut and not that it is wrong.
    check(findExactText(lv_layer_top(), "PLA HI...") != NULL,
          "the kind of the second slot is on the screen");
    check(findExactText(lv_layer_top(), "PETG") != NULL, "the fourth slot is on the screen");
    check(findExactText(lv_layer_top(), "EMPTY") != NULL, "the empty slot says so");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the list of the units");

    // The picture of the first page of the units, so the screen can be
    // looked at and not only counted.
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());
    harness_save(xtouch_host_picture("xtouch-ams-manager-1.ppm"));

    // The next page is the second unit, the one after that the external
    // spool.
    pressButton(lv_layer_top(), ">");
    check(findByText(lv_layer_top(), "2/3") != NULL, "the second unit is on the screen");

    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());
    harness_save(xtouch_host_picture("xtouch-ams-manager-2.ppm"));

    pressButton(lv_layer_top(), ">");
    check(findByText(lv_layer_top(), "3/3") != NULL, "the third page is on the screen");
    check(findByText(lv_layer_top(), "EXTERNAL SPOOL") != NULL,
          "the external spool has a page of its own");

    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());
    harness_save(xtouch_host_picture("xtouch-ams-manager-3.ppm"));

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the page of the external spool");

    // Back to the first unit.
    pressButton(lv_layer_top(), "<");
    pressButton(lv_layer_top(), "<");

    // The slot is chosen: the editor shows what is in it.
    pressExact(lv_layer_top(), "PLA");

    check(findByText(lv_layer_top(), "AMS 1   SLOT 1") != NULL,
          "the editor of the AMS shows the slot that is being changed");
    check(findByText(lv_layer_top(), "GFL99") != NULL,
          "the editor of the AMS shows the material of the slot");
    check(findByText(lv_layer_top(), "REMAINING 80%") != NULL,
          "the editor of the AMS shows what is left of the spool");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the slot");
    memoryMark("the slot");

    // The list of the materials.
    pressButton(lv_layer_top(), "SET MATERIAL");

    printf("  the list of the materials uses %u bytes, %u are left\n",
           (unsigned int)harness_memory_used(), (unsigned int)harness_memory_free());

    // The kinds of material stand in a row at the top that is scrolled
    // sideways, and the spools of the user come first.
    check(findExactText(lv_layer_top(), "MY SPOOLS") != NULL,
          "the list of the materials has the spools of the user first");
    check(findExactText(lv_layer_top(), "PLA") != NULL,
          "the list of the materials has the kind of the spool in the slot");
    check(findExactText(lv_layer_top(), "ABS") != NULL,
          "the list of the materials has a kind for every material");
    check(findExactText(lv_layer_top(), "MORE") != NULL,
          "the list of the materials has a way into all the kinds");

    // The profiles of the kind of material are below the row.
    check(findExactText(lv_layer_top(), "PLA") != NULL,
          "the list of the materials shows the profiles of the kind");
    check(findByText(lv_layer_top(), "COLOURS") != NULL,
          "the list of the materials says how many colours a profile has");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the list of the materials");
    memoryMark("the picker");

    // The kind of material of another kind: the profiles of it are shown.
    pressLabel(lv_layer_top(), "ABS");

    lv_obj_t *abs = findExactText(lv_layer_top(), "ABS");
    check(abs != NULL, "the list of the materials has the kind of material");

    // The profiles of the other kinds are not in the list any more.
    lv_obj_t *basic = findByText(lv_layer_top(), "PLA Basic");
    check(basic == NULL || !isReallyVisible(basic),
          "the list of the materials only shows the kind that was chosen");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the list of one kind of material");

    // The list of all the kinds.
    //
    // The row of the kinds holds the kinds that are used most: a chip takes
    // three hundred bytes of the memory of the device and there are more
    // kinds than fit on the screen. The rest of them are a page at a time.
    pressLabel(lv_layer_top(), "MORE");

    check(findByText(lv_layer_top(), "KINDS OF MATERIAL") != NULL,
          "the list of all the kinds has a title");
    check(findByText(lv_layer_top(), "HIPS") != NULL,
          "the list of all the kinds has the kinds of the first page");
    check(findByText(lv_layer_top(), "PROFILES") != NULL,
          "the list of all the kinds says how much there is to choose from");

    // The list of the kinds is a page at a time, so the kinds with a long
    // name are on a page of their own.
    pressButton(lv_layer_top(), ">");

    check(findByText(lv_layer_top(), "PETG HF") != NULL,
          "the list of all the kinds has the kinds with a long name");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the list of all the kinds");
    memoryMark("the list of all the kinds");

    // A kind of the list is chosen: the profiles of it are shown.
    pressButton(lv_layer_top(), "< BACK");

    check(findByText(lv_layer_top(), "COLOURS") != NULL,
          "the way back from the list of all the kinds leads to the profiles");

    // A profile of the kind: the colours of it are shown.
    pressButton(lv_layer_top(), "ABS");

    check(findByText(lv_layer_top(), "< BACK") != NULL,
          "the colours of a profile have a way back to the profiles");
    check(findByText(lv_layer_top(), "ABS") != NULL,
          "the colours of a profile say which profile they belong to");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the colours of a profile");
    memoryMark("the colours");

    // The way back to the profiles.
    pressButton(lv_layer_top(), "< BACK");

    check(findByText(lv_layer_top(), "COLOURS") != NULL,
          "the way back from the colours leads to the profiles");

    // The spools of the user.
    pressLabel(lv_layer_top(), "MY SPOOLS");

    check(findByText(lv_layer_top(), "Bambu PLA Silk") != NULL,
          "the list of the materials has the spools of the account");
    check(findByText(lv_layer_top(), "x2") != NULL,
          "the list of the materials says how many spools there are");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the spools of the user");

    // A spool of the account of the user is chosen.
    pressButton(lv_layer_top(), "Bambu PLA Silk");

    check(findByText(lv_layer_top(), "AMS 1   SLOT 1") != NULL,
          "the editor of the AMS goes back to the slot");

    // The device tells the printer what is in the slot.
    check(strcmp(xTouchAmsFilamentSetting.tray_info_idx, "GFLR1") == 0,
          "the device tells the printer the id of the spool that was chosen");
    check(strcmp(xTouchAmsFilamentSetting.tray_type, "PLA SILK") == 0,
          "the device tells the printer the kind of the spool that was chosen");
    check(xTouchAmsFilamentSetting.ams_id == 0 && xTouchAmsFilamentSetting.slot_id == 0,
          "the device tells the printer the slot that was chosen");
    check(xTouchAmsFilamentSetting.nozzle_temp_min == 190 &&
              xTouchAmsFilamentSetting.nozzle_temp_max == 230,
          "the device tells the printer the temperatures of the spool");

    // The manual entry: a material the library does not know.
    pressButton(lv_layer_top(), "SET MATERIAL");
    pressButton(lv_layer_top(), "CUSTOM");

    check(findByText(lv_layer_top(), "CUSTOM MATERIAL") != NULL,
          "the editor of the AMS has a place for a material of its own");
    check(findByText(lv_layer_top(), "MIN 190") != NULL,
          "the manual entry has the lowest temperature");
    check(findByText(lv_layer_top(), "MAX 230") != NULL,
          "the manual entry has the highest temperature");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the manual entry");
    memoryMark("the manual entry");

    // The kind of material is chosen, the temperatures are moved and the
    // material is saved.
    pressLabel(lv_layer_top(), "TPU");

    // The kind of the material brings the temperatures and the id of the
    // generic material of that kind with it, so the printer always gets a
    // material it knows.
    check(findByText(lv_layer_top(), "MIN 200") != NULL &&
              findByText(lv_layer_top(), "MAX 240") != NULL,
          "the manual entry takes the temperatures of the kind that was chosen");

    pressButton(lv_layer_top(), "SAVE");

    check(strcmp(xTouchAmsFilamentSetting.tray_type, "TPU") == 0,
          "the device tells the printer the kind of the material of the user");
    check(strcmp(xTouchAmsFilamentSetting.tray_info_idx, "GFU99") == 0,
          "the device tells the printer the id of the kind of the user");

    // The material of the user is in the library now.
    const XTouchMaterial *tpu = xtouch_materials_find_by_id("GFU99");
    check(tpu != NULL && tpu->source == XTOUCH_MATERIAL_SOURCE_CUSTOM,
          "the material of the user is in the library of the device");

    // The slot is emptied: the printer is told there is no spool in it.
    pressButton(lv_layer_top(), "CLEAR");

    check(strcmp(xTouchAmsFilamentSetting.tray_info_idx, "no_filament") == 0,
          "the device tells the printer the slot is empty");

    // The device is put back the way it was.
    memset(&bambuStatus, 0, sizeof(bambuStatus));
    memset(&xTouchAmsFilamentSetting, 0, sizeof(xTouchAmsFilamentSetting));

    ui_amsEditor_close();
    lv_timer_handler();

    forgetScreen(&ui_filamentScreen);
}

// The slots of the AMS stand in the top bar of the home screen, next to
// the sign of the network and the camera. They are always there, so the
// section of the filament does not move, and they carry the colours of the
// The light of the chamber.
//
// The button shows the light as the printer says it is. When the printer is
// not there, the button says that instead of pretending that something
// happened.
//
// The mark of the light is always the bulb: the font of the device has no
// mark for a warning, so a bulb that is red says what a warning mark would
// say. A mark that the font does not have is a hole on the screen.
static void test_the_light_of_the_chamber(void)
{
    printf("the light of the chamber\n");

    memset(&bambuStatus, 0, sizeof(bambuStatus));

    // The light of the chamber belongs to the settings of the device. It is
    // not on the screen of the home: the home is about the print, and the
    // light is a setting of the printer.
    loadScreen(4);
    lv_timer_handler();

    check(findByText(ui_settingsComponent, "Chamber light") != NULL,
          "the settings of the device have the light of the chamber");

    lv_obj_t *icon = findExactText(ui_settingsComponent, "w");

    check(icon != NULL, "the settings of the device have the bulb of the light");

    if (icon == NULL)
    {
        forgetScreen(&ui_settingsScreen);
        return;
    }

    // The printer says the light is on.
    XTOUCH_MESSAGE_DATA message;
    message.data = 1;
    lv_msg_send(XTOUCH_ON_LIGHT_REPORT, &message);
    lv_timer_handler();

    check(strcmp(lv_label_get_text(icon), "w") == 0, "the bulb is still the bulb when the light is on");

    lv_color_t on = lv_obj_get_style_text_color(icon, LV_PART_MAIN);
    check(on.full == lv_color_hex(0x2aff00).full, "the bulb is green when the light is on");

    // The printer says the light is off.
    message.data = 0;
    lv_msg_send(XTOUCH_ON_LIGHT_REPORT, &message);
    lv_timer_handler();

    check(strcmp(lv_label_get_text(icon), "w") == 0, "the bulb is still the bulb when the light is off");

    lv_color_t off = lv_obj_get_style_text_color(icon, LV_PART_MAIN);
    check(off.full == lv_color_hex(0x888888).full, "the bulb is grey when the light is off");

    // The printer is not there: the commands cannot go out.
    lv_msg_send(XTOUCH_ON_PRINTER_AWAY, NULL);
    lv_timer_handler();

    check(strcmp(lv_label_get_text(icon), "w") == 0, "the bulb is still the bulb when the printer is away");

    lv_color_t away = lv_obj_get_style_text_color(icon, LV_PART_MAIN);
    check(away.full == lv_color_hex(0xff3b30).full, "the bulb is red when the printer is away");

    // Every mark the device shows has to be in the font of the device.
    const char *marks[] = {"w", "x", "y", "p", "0", "1", "2", "3", "h", "f", "e", "g"};

    for (unsigned int i = 0; i < sizeof(marks) / sizeof(marks[0]); i++)
    {
        lv_font_glyph_dsc_t glyph;

        bool found = lv_font_get_glyph_dsc(&ui_font_xlcd, &glyph, marks[i][0], 0);
        check(found, "the mark of the device is in the font of the device");
    }

    forgetScreen(&ui_settingsScreen);
}

// The filaments that are in the slots.
static void test_the_slots_in_the_top_bar(void)
{
    printf("the slots in the top bar\n");

    // The printer has one AMS with four slots and an external spool.
    memset(&bambuStatus, 0, sizeof(bambuStatus));

    bambuStatus.ams_unit_count = 1;

    XTouchAmsUnit *unit = &bambuStatus.ams_units[0];
    unit->id = 0;
    unit->exist = true;
    unit->humidity = 42;
    unit->temp = 23.0f;

    const char *colours[4] = {"FF0000FF", "00FF00FF", "0000FFFF", "FFFFFF00"};

    for (int tray = 0; tray < XTOUCH_AMS_MAX_TRAYS; tray++)
    {
        unit->trays[tray].id = tray;
        unit->trays[tray].exist = tray != 2; // the third slot is empty
        strncpy(unit->trays[tray].tray_color, colours[tray], sizeof(unit->trays[tray].tray_color) - 1);
    }

    loadScreen(0);
    lv_timer_handler();

    lv_obj_t *strip = ui_home_ams_strip();

    check(strip != NULL, "the home screen has the strip of the slots");
    check(isReallyVisible(strip), "the strip of the slots is always on the screen");

    // The four boxes are there and they are not hidden.
    for (int box = 0; box < 4; box++)
    {
        lv_obj_t *colour = lv_obj_get_child(strip, box);
        check(colour != NULL, "the strip of the slots has four boxes");
        check(colour != NULL && isReallyVisible(colour), "the boxes of the slots are on the screen");
    }

    // The boxes carry the colours of the filaments that are in the slots.
    for (int box = 0; box < 4; box++)
    {
        lv_obj_t *colour = lv_obj_get_child(strip, box);
        if (colour == NULL)
        {
            continue;
        }

        // The colour of the printer is written as "RRGGBBAA"; the screen
        // takes the first six of them.
        char rgb[7];
        strncpy(rgb, colours[box], 6);
        rgb[6] = '\0';

        lv_color_t wanted = lv_color_hex(strtoul(rgb, NULL, 16));
        lv_color_t shown = lv_obj_get_style_bg_color(colour, LV_PART_MAIN);

        if (box == 2)
        {
            check(shown.full != wanted.full,
                  "the empty slot does not carry the colour of a filament");
        }
        else
        {
            check(shown.full == wanted.full,
                  "the box of the slot carries the colour of the filament");
        }
    }

    // A box is touched: the list of the slots of the AMS opens. It is the
    // same page that the button "AMS SLOTS" of the filament screen opens,
    // so the user has one place to go to from everywhere on the device.
    lv_obj_t *first = lv_obj_get_child(strip, 0);
    lv_event_send(first, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();

    check(findByText(lv_layer_top(), "AMS 1") != NULL,
          "the editor of the AMS opens on the list of the slots");
    check(findByText(lv_layer_top(), "AMS 1   SLOT 1") == NULL,
          "the editor of the AMS does not open on a single slot");

    ui_amsEditor_close();
    lv_timer_handler();

    // The home screen was thrown away while the editor was there: the editor
    // covers the whole screen, and the memory of the device is better off
    // without it. It is built again now, so the strip of the slots is a new
    // one.
    strip = ui_home_ams_strip();

    check(strip != NULL, "the home screen is there again with its strip of the slots");

    if (strip == NULL)
    {
        return;
    }

    // The printer says nothing at all: the boxes are still there, so the
    // screen does not move.
    memset(&bambuStatus, 0, sizeof(bambuStatus));

    ui_home_update_ams();
    lv_timer_handler();

    check(isReallyVisible(strip), "the strip of the slots stays on the screen without a printer");

    lv_obj_t *empty = lv_obj_get_child(strip, 0);
    lv_color_t shown = lv_obj_get_style_bg_color(empty, LV_PART_MAIN);
    check(shown.full == lv_color_hex(0x3A3A3C).full,
          "the box of a slot without a printer is the colour of an empty slot");

    // The external spool of the printer stands in the first box.
    bambuStatus.vt_tray_count = 1;
    bambuStatus.vt_tray[0].exist = true;
    strcpy(bambuStatus.vt_tray[0].tray_color, "123456FF");

    ui_home_update_ams();
    lv_timer_handler();

    shown = lv_obj_get_style_bg_color(empty, LV_PART_MAIN);
    check(shown.full == lv_color_hex(0x123456).full,
          "the first box carries the colour of the external spool");

    // A box is touched without an AMS: the list of the slots opens, and the
    // external spool is on it.
    lv_event_send(empty, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();

    check(findByText(lv_layer_top(), "AMS 1") != NULL,
          "the editor of the AMS opens on the list of the slots without an AMS");

    // The external spool has a page of its own, behind the units.
    pressButton(lv_layer_top(), ">");
    lv_timer_handler();

    check(findByText(lv_layer_top(), "EXTERNAL SPOOL") != NULL,
          "the list of the slots has the external spool");

    ui_amsEditor_close();
    lv_timer_handler();

    memset(&bambuStatus, 0, sizeof(bambuStatus));

    forgetScreen(&ui_homeScreen);
}

// The mark of the code of the page in the top bar.
//
// The mark is the way to the page of the setup from the home screen, so it
// has to be there, it has to be touchable and it must not push the boxes of
// the slots out of their place.
static void test_the_mark_of_the_code(void)
{
    printf("the mark of the code in the top bar\n");

    // The state of the portal is put back at the end of the test, so the
    // tests that come after it see the device as they left it.
    const char *savedSsid = harnessProvisionSsid;
    const char *savedPassword = harnessProvisionPassword;
    bool savedOnNetwork = harnessProvisionOnNetwork;

    memset(&bambuStatus, 0, sizeof(bambuStatus));

    loadScreen(0);
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    lv_obj_t *mark = ui_home_code_mark();

    check(mark != NULL, "the home screen has the mark of the code");
    check(mark != NULL && isReallyVisible(mark), "the mark of the code is on the screen");

    lv_obj_t *strip = ui_home_ams_strip();

    check(strip != NULL, "the home screen has the strip of the slots");

    if (mark == NULL || strip == NULL)
    {
        return;
    }

    lv_area_t markArea;
    areaOf(mark, &markArea);

    lv_area_t stripArea;
    areaOf(strip, &stripArea);

    // The mark stands between the marks of the printer and the boxes of the
    // slots, and it touches neither of them.
    check(markArea.x2 < stripArea.x1, "the mark of the code does not touch the boxes of the slots");
    check(markArea.x1 > 95, "the mark of the code stands after the marks of the printer");

    // The boxes of the slots keep their place: the strip ends where the top
    // bar ends, with the margin of the bar.
    lv_area_t barArea;
    areaOf(lv_obj_get_parent(strip), &barArea);

    check(stripArea.x2 == barArea.x2 - 8,
          "the boxes of the slots keep their place in the top bar");

    // The mark of the code is a picture of a code: it has dark squares and
    // light ones, and the light ones are the colour of the top bar.
    lv_area_t middle;
    middle.x1 = markArea.x1 + 1;
    middle.x2 = markArea.x1 + 5;
    middle.y1 = markArea.y1 + 1;
    middle.y2 = markArea.y1 + 5;

    int dark = harness_count_different(&middle, lv_color_hex(0x555555));

    check(dark > 0, "the mark of the code has the dark squares of a code");

    // The camera of the printer can come and go: the mark of the camera goes
    // with it, and the boxes of the slots and the mark of the code keep their
    // place. A box of a filament that moves every time the printer says
    // something about its camera is a box that lies to the user.
    lv_area_t markAreaAfter;
    lv_area_t stripAreaAfter;

    bambuStatus.has_ipcam = true;
    bambuStatus.camera_timelapse = true;
    lv_msg_send(XTOUCH_ON_IPCAM, NULL);
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    check(harness_find_text(lv_scr_act(), "y 2") != NULL,
          "the mark of the camera grows when the camera takes a picture every layer");

    areaOf(strip, &stripAreaAfter);

    check(stripAreaAfter.x2 == barArea.x2 - 8,
          "the boxes of the slots keep their place when the camera is there");

    bambuStatus.has_ipcam = false;
    lv_msg_send(XTOUCH_ON_IPCAM, NULL);
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());

    areaOf(mark, &markAreaAfter);

    areaOf(strip, &stripAreaAfter);

    check(markAreaAfter.x1 == markArea.x1,
          "the mark of the code keeps its place when the camera is gone");
    check(stripAreaAfter.x2 == barArea.x2 - 8,
          "the boxes of the slots keep their place when the camera is gone");
    check(harness_find_text(lv_scr_act(), "y") == NULL,
          "the mark of the camera is gone when the printer has no camera");

    // A touch on the mark opens the page of the setup with the code of it.
    harnessProvisionSsid = "HexRebuilt-WiFi";
    harnessProvisionOnNetwork = true;

    lv_event_send(mark, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();

    check(ui_provision_is_open(), "the mark of the code opens the screen of the setup");

    ui_provision_close();
    lv_timer_handler();

    harnessProvisionSsid = savedSsid;
    harnessProvisionPassword = savedPassword;
    harnessProvisionOnNetwork = savedOnNetwork;

    forgetScreen(&ui_homeScreen);
}

// The editor of the AMS is never empty. When the printer does not say
// anything - it is asleep, or the status comes from somewhere else - the
// editor still shows a unit and the external spool.
static void test_the_editor_without_a_printer(void)
{
    printf("the editor of the AMS without a printer\n");

    memset(&bambuStatus, 0, sizeof(bambuStatus));

    // The device remembers that the printer had two units.
    xTouchConfig.xTouchAmsUnits = 2;

    ui_amsEditor_open();
    lv_timer_handler();

    check(findByText(lv_layer_top(), "AMS 1   NOT REPORTED") != NULL,
          "the editor of the AMS shows the unit that was seen last");
    check(findByText(lv_layer_top(), "1/3") != NULL,
          "the editor of the AMS counts the units that were seen last and the external spool");

    // The external spool is always there. There are two units and the
    // external spool, so the third page is the external spool.
    pressButton(lv_layer_top(), ">");
    pressButton(lv_layer_top(), ">");

    check(findByText(lv_layer_top(), "EXTERNAL SPOOL") != NULL,
          "the editor of the AMS offers the external spool without a printer");

    ui_amsEditor_close();
    lv_timer_handler();

    // Nothing was ever seen: one unit is assumed, so the editor is not
    // empty either.
    xTouchConfig.xTouchAmsUnits = 0;

    ui_amsEditor_open();
    lv_timer_handler();

    check(findByText(lv_layer_top(), "/2") != NULL,
          "the editor of the AMS is not empty when nothing was ever seen");

    // The first page is the unit that is assumed.
    pressButton(lv_layer_top(), "<");
    pressButton(lv_layer_top(), "<");

    check(findByText(lv_layer_top(), "AMS 1   NOT REPORTED") != NULL,
          "the editor of the AMS assumes one unit when nothing was ever seen");

    ui_amsEditor_close();
    lv_timer_handler();

    xTouchConfig.xTouchAmsUnits = 0;
}

// The screen of the filament.
//
// The spool of the filament stands between the buttons that load and unload
// it. It has to have room of its own: a spool that stands on the buttons
// around it is a spool the user cannot read.
static void test_the_screen_of_the_filament(void)
{
    printf("the screen of the filament\n");

    loadScreen(3);
    lv_timer_handler();

    LabelEntry labels[MAX_LABELS];
    int count = collectLabels(ui_filamentScreen, labels, 0);

    printf("  the screen of the filament carries %d texts\n", count);

    for (int i = 0; i < count; i++)
    {
        printf("  the text \"%s\" is in %d,%d - %d,%d\n",
               labels[i].text,
               labels[i].area.x1, labels[i].area.y1,
               labels[i].area.x2, labels[i].area.y2);
    }

    // The spool of the filament stands between the unload and the load. It
    // may not stand on either of them.
    //
    // The texts are looked for in the part of the screen with the filament
    // and not in the whole screen: the side bar has a mark of its own that
    // is the same letter.
    lv_obj_t *unload = findExactText(ui_filamentComponent, "UN\nLOAD");
    lv_obj_t *spool = findExactText(ui_filamentComponent, "n");
    lv_obj_t *load = findExactText(ui_filamentComponent, "LOAD");

    check(unload != NULL, "the screen of the filament has an unload button");
    check(spool != NULL, "the screen of the filament has the spool of the filament");
    check(load != NULL, "the screen of the filament has a load button");

    if (unload != NULL && spool != NULL && load != NULL)
    {
        lv_area_t unloadArea;
        lv_area_t spoolArea;
        lv_area_t loadArea;

        areaOf(unload, &unloadArea);
        areaOf(spool, &spoolArea);
        areaOf(load, &loadArea);

        // The spool is between the two buttons: it does not touch the one
        // above it and it does not touch the one below it.
        check(spoolArea.y1 >= unloadArea.y2, "the spool does not stand on the unload button");
        check(spoolArea.y2 <= loadArea.y1, "the spool does not stand on the load button");
    }

    // The picture of the screen is taken while the screen is still there.
    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());
    harness_save(xtouch_host_picture("xtouch-filament.ppm"));

    forgetScreen(&ui_filamentScreen);
}

// The objects of the plate.
//
// The button of the objects is on the home screen while the printer prints,
// and it opens a panel with the plate of the printer on it. The front of the
// printer is at the bottom of the plate, the way the user sees it when he
// looks into the printer.
static void test_the_objects_of_the_plate(void)
{
    printf("the objects of the plate\n");

    memset(&bambuStatus, 0, sizeof(bambuStatus));
    bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;

    // Two objects on the plate: one near the front left corner and one near
    // the back right corner.
    const int ids[2] = {504, 505};
    const float x[2] = {64.0f, 192.0f};
    const float y[2] = {64.0f, 192.0f};

    harness_objects_place(2, ids, x, y);
    harness_objects_bed(256.0f, 256.0f);
    harness_objects_watch();

    loadScreen(0);
    lv_timer_handler();

    // The picture of the home screen is taken while it is still there.
    lv_refr_now(lv_disp_get_default());
    harness_save(xtouch_host_picture("xtouch-home-objects.ppm"));

    // The button of the objects is on the home screen.
    lv_obj_t *button = findByText(ui_homeComponent, "OBJECTS");

    check(button != NULL, "the home screen has the button of the objects");
    check(button != NULL && isReallyVisible(button), "the button of the objects is on the screen");

    // The button does not stand on the buttons of the transport.
    lv_obj_t *play = findExactText(ui_homeComponent, "0");
    lv_obj_t *stop = findExactText(ui_homeComponent, "1");

    check(play != NULL, "the home screen has the button of the pause");
    check(stop != NULL, "the home screen has the button of the stop");

    if (button != NULL && play != NULL && stop != NULL)
    {
        lv_area_t buttonArea;
        lv_area_t playArea;
        lv_area_t stopArea;

        areaOf(button, &buttonArea);
        areaOf(play, &playArea);
        areaOf(stop, &stopArea);

        printf("  the button of the objects is in %d,%d - %d,%d\n",
               buttonArea.x1, buttonArea.y1, buttonArea.x2, buttonArea.y2);
        printf("  the pause is in %d,%d - %d,%d and the stop in %d,%d - %d,%d\n",
               playArea.x1, playArea.y1, playArea.x2, playArea.y2,
               stopArea.x1, stopArea.y1, stopArea.x2, stopArea.y2);

        check(buttonArea.x1 >= playArea.x2, "the button of the objects is at the right of the pause");
        check(buttonArea.x1 >= stopArea.x2, "the button of the objects is at the right of the stop");
        check(buttonArea.x2 <= 320, "the button of the objects is on the screen of the device");
    }

    // The touch on the button opens the panel of the objects.
    lv_event_send(button, LV_EVENT_CLICKED, NULL);
    lv_timer_handler();

    check(findByText(lv_layer_top(), "OBJECTS") != NULL, "the panel of the objects opens");
    check(findByText(lv_layer_top(), "SKIP") != NULL, "the panel of the objects has the button of the skip");
    check(findByText(lv_layer_top(), "CLEAR") != NULL, "the panel of the objects has the button that gives the choice up");
    check(findByText(lv_layer_top(), "RELOAD") != NULL, "the panel of the objects has the button that reads the plate again");

    // The plate is on the panel, and it is drawn.
    lv_obj_t *plate = ui_objectSkip_plate();

    check(plate != NULL, "the panel of the objects has the plate");

    lv_timer_handler();
    lv_refr_now(lv_disp_get_default());
    harness_save(xtouch_host_picture("xtouch-objects.ppm"));

    if (plate == NULL)
    {
        return;
    }

    lv_area_t plateArea;
    areaOf(plate, &plateArea);

    // The bed of the printer is drawn on the plate.
    lv_color_t bed = lv_color_hex(0x2c2c2e);
    lv_color_t pixel;

    check(harness_pixel(plateArea.x1 + 4, plateArea.y1 + 4, &pixel) && pixel.full == bed.full,
          "the plate of the printer is drawn");

    // The colours of the objects of the plate.
    //
    // Three colours, three meanings: an object that the user has touched is
    // red with a white edge, an object that the printer has skipped already
    // is red with a dark red edge, and an object that is not touched is grey.
    // The user has to see at a glance what is going to be skipped and what has
    // been skipped already.
    {
        // The place of an object on the plate, in pixels.
        //
        // The bed of the printer is 256 by 256 millimetres and the plate is
        // drawn in UI_OBJ_PLATE_SIZE pixels: the places of the objects are
        // the same places that the panel draws them in.
        const int plateSize = 176;
        const int centreX = plateArea.x1 + 1 + (int)(64.0f / 256.0f * (plateSize - 2));
        const int centreY = plateArea.y1 + 1 + (int)((256.0f - 64.0f) / 256.0f * (plateSize - 2));

        // The colour of the object, the edge of the object, and the colour of
        // the plate beside it.
        lv_color_t fill;
        lv_color_t edge;
        lv_color_t beside;

        check(harness_pixel(centreX + 7, centreY, &fill),
              "the object on the plate can be read");
        check(harness_pixel(centreX - 10, centreY, &edge),
              "the edge of the object on the plate can be read");
        check(harness_pixel(centreX + 14, centreY, &beside),
              "the plate beside the object can be read");

        // The object is not touched yet: it is grey.
        check(fill.full == lv_color_hex(0x3a3a3c).full,
              "the object that is not touched is grey");
        check(edge.full == lv_color_hex(0x8e8e93).full,
              "the edge of the object that is not touched is muted");
    }

    // The front of the printer is at the bottom of the plate: an object that
    // is near the front of the plate (a small y in millimetres) is near the
    // bottom of the drawing (a big y in pixels).
    check(ui_objectSkip_object_at(plateArea.x1 + 1 + 43, plateArea.y1 + 1 + 130) == 1,
          "the object that is near the front of the plate is at the bottom of the drawing");
    check(ui_objectSkip_object_at(plateArea.x1 + 1 + 130, plateArea.y1 + 1 + 43) == 2,
          "the object that is near the back of the plate is at the top of the drawing");
    check(ui_objectSkip_object_at(plateArea.x1 + 2, plateArea.y1 + 2) == -1,
          "there is no object in the corner of the plate");

    // A touch on the plate chooses the object under the finger.
    harness_finger_touch(plateArea.x1 + 1 + 43, plateArea.y1 + 1 + 130);

    check(xtouch_objects_selected(0), "the object under the finger is chosen");
    check(!xtouch_objects_selected(1), "the other object is not chosen");

    // The object that the user has touched is red, with a white edge.
    //
    // The red is the red of the skip: the user has to see at a glance what is
    // going to be skipped. The white edge says that it can still be given up.
    {
        const int plateSize = 176;
        const int centreX = plateArea.x1 + 1 + (int)(64.0f / 256.0f * (plateSize - 2));
        const int centreY = plateArea.y1 + 1 + (int)((256.0f - 64.0f) / 256.0f * (plateSize - 2));

        lv_color_t fill;
        lv_color_t edge;

        lv_timer_handler();
        lv_refr_now(lv_disp_get_default());

        check(harness_pixel(centreX + 7, centreY, &fill) &&
                  fill.full == lv_color_hex(0xd32f2f).full,
              "the object that the user has touched is red");
        check(harness_pixel(centreX - 10, centreY, &edge) &&
                  edge.full == lv_color_hex(0xffffff).full,
              "the edge of the object that is going to be skipped is white");

        // The picture of the panel with the object that is going to be
        // skipped.
        harness_save(xtouch_host_picture("xtouch-objects-skipping.ppm"));
    }

    // The panel says which object was chosen.
    check(findByText(lv_layer_top(), "1 object504.stl") != NULL,
          "the panel says which object was chosen");

    // The button of the skip tells the printer to skip the chosen objects.
    //
    // The button is looked for by its exact text: the note of the panel
    // says "SKIPS" as well, and a press on a note is a press on nothing.
    pressExact(lv_layer_top(), "SKIP");
    lv_timer_handler();

    check(findByText(lv_layer_top(), "THE PRINTER SKIPS THEM AFTER THIS LAYER") != NULL,
          "the panel says when the printer skips the objects");

    // When the command does not go out, the panel says so: a panel that says
    // the printer is skipping the objects when nothing went out is a lie.
    harness_objects_skip_goes_out(false);

    pressExact(lv_layer_top(), "SKIP");
    lv_timer_handler();

    check(findByText(lv_layer_top(), "THE COMMAND DID NOT GO OUT") != NULL,
          "the panel says when the command did not go out");

    harness_objects_skip_goes_out(true);

    // The button that gives the choice up takes it back.
    pressButton(lv_layer_top(), "CLEAR");
    lv_timer_handler();

    check(!xtouch_objects_selected(0), "the choice is given up");
    check(findByText(lv_layer_top(), "THE CHOICE IS GIVEN UP") != NULL,
          "the panel says that the choice is given up");

    // The printer says that the object is skipped. The panel says so when
    // the object is touched: what is skipped cannot be taken back.
    {
        int skipped[1] = {504};

        xtouch_objects_report_skipped(skipped, 1);

        harness_finger_touch(plateArea.x1 + 1 + 43, plateArea.y1 + 1 + 130);

        check(findByText(lv_layer_top(), "THE PRINTER SKIPPED IT ALREADY") != NULL,
              "the panel says that the printer skipped the object already");

        // The object that the printer has skipped is red as well, with a dark
        // red edge: the dark edge says that it cannot be taken back.
        {
            const int plateSize = 176;
            const int centreX = plateArea.x1 + 1 + (int)(64.0f / 256.0f * (plateSize - 2));
            const int centreY = plateArea.y1 + 1 + (int)((256.0f - 64.0f) / 256.0f * (plateSize - 2));

            lv_color_t fill;
            lv_color_t edge;

            lv_timer_handler();
            lv_refr_now(lv_disp_get_default());

            check(harness_pixel(centreX + 7, centreY, &fill) &&
                      fill.full == lv_color_hex(0xd32f2f).full,
                  "the object that the printer has skipped is red");
            check(harness_pixel(centreX - 10, centreY, &edge) &&
                      edge.full == lv_color_hex(0x7a1a1a).full,
                  "the edge of the object that is skipped already is dark red");

            // The picture of the panel with the object that is skipped
            // already.
            harness_save(xtouch_host_picture("xtouch-objects-skipped.ppm"));
        }
    }

    // The word of the button of RELOAD fits in the button.
    //
    // The button was too narrow for the word: the word was cut and the user
    // could not read what the button does.
    {
        lv_obj_t *word = findExactText(lv_layer_top(), "RELOAD");

        check(word != NULL, "the panel has the button that reads the plate again");

        if (word != NULL)
        {
            // The button is the father of the word.
            lv_obj_t *button = lv_obj_get_parent(word);

            check(button != NULL, "the word of RELOAD is in a button");

            if (button != NULL)
            {
                lv_area_t wordArea;
                lv_area_t buttonArea;
                lv_point_t textSize;

                lv_obj_update_layout(word);
                lv_obj_get_content_coords(word, &wordArea);
                areaOf(button, &buttonArea);

                // The size of the word itself, with the font of the panel.
                lv_txt_get_size(&textSize, "RELOAD", &lv_font_montserrat_14, 0, 0,
                                LV_COORD_MAX, LV_TEXT_FLAG_NONE);

                printf("  the word of RELOAD is %d pixels wide, the button is %d pixels wide\n",
                       (int)textSize.x, (int)(buttonArea.x2 - buttonArea.x1 + 1));

                check(textSize.x <= buttonArea.x2 - buttonArea.x1 + 1,
                      "the word of RELOAD is not wider than its button");

                // The word is in the middle of the button, and it does not go
                // over the edge of it.
                check(wordArea.x1 >= buttonArea.x1 && wordArea.x2 <= buttonArea.x2,
                      "the word of RELOAD is inside its button");
                check(textSize.x <= wordArea.x2 - wordArea.x1 + 1,
                      "the word of RELOAD fits in the place it is drawn in");
            }
        }
    }

    // The panel closes and the home screen comes back.
    pressExact(lv_layer_top(), "X");
    lv_timer_handler();

    check(findByText(ui_homeComponent, "OBJECTS") != NULL,
          "the home screen is there again with the button of the objects");

    // Without a Bambuddy there is no list of objects, and the panel says so.
    strcpy(xTouchConfig.xTouchBambuddyUrl, "http://bambuddy.local");

    harness_objects_answer(false);
    harness_objects_place(0, NULL, NULL, NULL);

    ui_objectSkip_open();
    lv_timer_handler();

    // The plate is read in the background: the panel waits for the answer
    // and says that it is reading until the answer comes.
    harness_advance(300);
    lv_timer_handler();

    check(findByText(lv_layer_top(), "BAMBUBUDDY DID NOT ANSWER") != NULL,
          "the panel says that Bambuddy did not answer");

    ui_objectSkip_close();
    lv_timer_handler();

    // Without the address of a Bambuddy the panel says where the list of the
    // objects comes from.
    xTouchConfig.xTouchBambuddyUrl[0] = '\0';

    ui_objectSkip_open();
    lv_timer_handler();

    check(findByText(lv_layer_top(), "THE LIST OF THE OBJECTS COMES FROM BAMBUBUDDY") != NULL,
          "the panel says where the list of the objects comes from");

    ui_objectSkip_close();
    lv_timer_handler();

    harness_objects_answer(true);

    forgetScreen(&ui_homeScreen);
}

// The status of the printer has to reach the screen.
//
// The sources of the status fill the model of the printer from their own
// task, and the screen waits to be told. A source that fills the model and
// says nothing leaves the screen showing the numbers it was built with, and
// the user thinks the printer has stopped reporting.
static void test_the_status_reaches_the_screen(void)
{
    printf("the status of the printer reaches the screen\n");

    memset(&bambuStatus, 0, sizeof(bambuStatus));

    loadScreen(0);
    lv_timer_handler();

    // The screen is built with nothing in it: it does not know the
    // temperature of the printer yet.
    check(findByText(lv_scr_act(), "111") == NULL,
          "the screen does not know the temperature of the printer yet");

    // The source of the status fills the model of the printer.
    bambuStatus.bed_temper = 111.0;
    bambuStatus.nozzle_temper = 222.0;
    bambuStatus.bed_target_temper = 60.0;
    bambuStatus.nozzle_target_temper = 210.0;
    bambuStatus.chamber_temper = 33.0;
    bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;
    bambuStatus.current_layer = 12;
    bambuStatus.total_layers = 34;
    bambuStatus.mc_print_percent = 35;
    bambuStatus.mc_left_time = 1234;

    // And the screen is told.
    xtouch_status_publish();
    lv_timer_handler();

    check(findByText(lv_scr_act(), "111") != NULL,
          "the temperature of the bed reaches the screen");

    check(findByText(lv_scr_act(), "222") != NULL,
          "the temperature of the nozzle reaches the screen");

    check(findByText(lv_scr_act(), "12/34") != NULL,
          "the layer of the print reaches the screen");

    check(findByText(lv_scr_act(), "35%") != NULL,
          "the progress of the print reaches the screen");

    // The word of the change is taken by the task of the user, so the screen
    // is told once and not twice.
    check(!xtouch_status_take_the_change(),
          "the word of the change is taken by the task of the user");

    xtouch_status_changed();
    check(xtouch_status_take_the_change(),
          "the word of the change is heard when the source says so");

    check(!xtouch_status_take_the_change(),
          "the word of the change is taken once");

    forgetScreen(&ui_homeScreen);
}

// The layout of every screen of the device.
//
// The screen of the device is small — 320 by 240 — and every screen of it
// has to fit in it. A text that stands outside is a text the user cannot
// read, a text that is cut off by its own box is a text the user cannot
// read either, and two texts that lie on top of each other are two texts
// the user cannot tell apart.
//
// The test looks at every screen of the device, one after the other, and
// says what is wrong with the place of every text of it. The picture of
// every screen is written down as well, so the layout can be looked at.
static void test_the_layout_of_every_screen(void)
{
    printf("the layout of every screen\n");

    int objects = 0;
    char what[220];

    // The screen of the introduction. The device shows it while it starts.
    loadScreen(-1);
    redrawEverything();

    memoryMark("the introduction");

    checkTheLayout(introScreen, 0x000000, "the introduction");

    objects = 0;
    checkTheObjectsAreOnTheScreen(introScreen, "the introduction", &objects);
    printf("  the introduction has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-intro.ppm");

    // The screen of the home, while the printer is not printing.
    //
    // The device throws the screen that is showing away when it builds the
    // next one, so the test does the same: the memory of the screen of the
    // home is the memory the device has.
    memset(&bambuStatus, 0, sizeof(bambuStatus));

    loadScreen(0);
    redrawEverything();

    memoryMark("the home");

    checkTheLayout(ui_homeScreen, 0x444444, "the home while the printer is idle");

    objects = 0;
    checkTheObjectsAreOnTheScreen(ui_homeScreen, "the home while the printer is idle", &objects);
    printf("  the home while the printer is idle has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-home-idle.ppm");

    // The screen of the home while the printer is printing: the transport,
    // the progress and the button of the objects are on it then.
    bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;
    bambuStatus.bed_temper = 60.0;
    bambuStatus.nozzle_temper = 220.0;
    bambuStatus.bed_target_temper = 60.0;
    bambuStatus.nozzle_target_temper = 220.0;
    bambuStatus.chamber_temper = 32.0;
    bambuStatus.current_layer = 12;
    bambuStatus.total_layers = 34;
    bambuStatus.mc_print_percent = 35;
    bambuStatus.mc_left_time = 1234;

    xtouch_status_publish();
    redrawEverything();

    checkTheLayout(ui_homeScreen, 0x444444, "the home while the printer is printing");

    objects = 0;
    checkTheObjectsAreOnTheScreen(ui_homeScreen, "the home while the printer is printing", &objects);
    printf("  the home while the printer is printing has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-home-printing.ppm");

    // The screen of the temperatures.
    loadScreen(1);
    redrawEverything();

    memoryMark("the temperatures");

    checkTheLayout(ui_temperatureScreen, 0x444444, "the temperatures");

    objects = 0;
    checkTheObjectsAreOnTheScreen(ui_temperatureScreen, "the temperatures", &objects);
    printf("  the temperatures have %d objects\n", objects);

    harness_save("test/host/ui/out/layout-temperature.ppm");

    // The screen of the controls.
    loadScreen(2);
    redrawEverything();

    memoryMark("the controls");

    checkTheLayout(ui_controlScreen, 0x444444, "the controls");

    objects = 0;
    checkTheObjectsAreOnTheScreen(ui_controlScreen, "the controls", &objects);
    printf("  the controls have %d objects\n", objects);

    harness_save("test/host/ui/out/layout-control.ppm");

    // The screen of the filament, without the editor of the AMS on it.
    loadScreen(3);
    redrawEverything();

    memoryMark("the filament");

    checkTheLayout(ui_filamentScreen, 0x444444, "the filament");

    objects = 0;
    checkTheObjectsAreOnTheScreen(ui_filamentScreen, "the filament", &objects);
    printf("  the filament has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-filament.ppm");

    // The editor of the AMS is on the top layer, over the screen of the
    // filament.
    ui_amsEditor_open();
    redrawEverything();

    memoryMark("the editor of the AMS");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the editor of the AMS");

    objects = 0;
    checkTheObjectsAreOnTheScreen(lv_layer_top(), "the editor of the AMS", &objects);
    printf("  the editor of the AMS has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-ams-editor.ppm");

    ui_amsEditor_close();
    lv_timer_handler();

    // The screen of the settings.
    loadScreen(4);
    redrawEverything();

    memoryMark("the settings");

    checkTheLayout(ui_settingsScreen, 0x444444, "the settings");

    objects = 0;
    checkTheObjectsAreOnTheScreen(ui_settingsScreen, "the settings", &objects);
    printf("  the settings have %d objects\n", objects);

    harness_save("test/host/ui/out/layout-settings.ppm");

    // The panel of the objects of the plate. It is on the top layer, over
    // the screen of the home.
    loadScreen(0);
    lv_timer_handler();

    const int ids[2] = {504, 505};
    const float places[2] = {64.0f, 192.0f};
    const float depths[2] = {64.0f, 192.0f};

    harness_objects_place(2, ids, places, depths);
    harness_objects_bed(256.0f, 256.0f);
    harness_objects_watch();

    ui_objectSkip_open();
    redrawEverything();

    memoryMark("the panel of the objects");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the panel of the objects");

    objects = 0;
    checkTheObjectsAreOnTheScreen(lv_layer_top(), "the panel of the objects", &objects);
    printf("  the panel of the objects has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-objects.ppm");

    ui_objectSkip_close();
    lv_timer_handler();

    // The screen of the setup, the way the user sees it when the device is
    // on the network of the user.
    //
    // The device shows the screen of the introduction under the portal when
    // it has no network, so the test does the same: the portal and the
    // screen under it have to fit in the memory of the device.
    //
    // The screen that was showing is thrown away first: the portal and the
    // screen of the introduction have to fit in the pool of the device.
    throwTheScreenAway();

    loadScreen(-1);
    lv_timer_handler();

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    harnessProvisionOnNetwork = true;

    ui_provision_open(true);
    redrawEverything();

    memoryMark("the screen of the setup");

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the screen of the setup");

    objects = 0;
    checkTheObjectsAreOnTheScreen(lv_layer_top(), "the screen of the setup", &objects);
    printf("  the screen of the setup has %d objects\n", objects);

    harness_save("test/host/ui/out/layout-setup.ppm");

    // The screen of the setup with a problem on it: the words of a problem
    // are longer than the words of the state of the portal, and they have to
    // fit in the screen.
    ui_provision_problem("THE COMMAND FAILED",
                          "the light of the chamber: THE INSTANCE DOES NOT ACCEPT THE KEY.");

    redrawEverything();

    checkTheLayout(lv_layer_top(), 0x1c1c1e, "the screen of the setup with a problem");

    harness_save("test/host/ui/out/layout-setup-problem.ppm");

    ui_provision_problem_clear();
    ui_provision_close();
    lv_timer_handler();

    // The screen of the introduction is thrown away as well: the test
    // leaves the memory of the device as it found it, so the tests that
    // come after have the room they need.
    throwTheScreenAway();

    // The state of the portal is put back as it was, so the tests that come
    // after see the same screen the user sees when the device has no
    // network.
    harnessProvisionState = XTOUCH_PROVISION_IDLE;
    harnessProvisionOnNetwork = false;

    memoryMark("the end of the layout");

    // The panels of the top layer of the device: the panel that asks
    // whether the user is sure, and the panel of the messages of the
    // printer. They are made when the device starts and they are hidden
    // until they are needed.
    {
        lv_obj_clear_flag(ui_confirmComponent, LV_OBJ_FLAG_HIDDEN);

        lv_timer_handler();
        lv_refr_now(lv_disp_get_default());

        checkTheLayout(ui_confirmComponent, 0x000000, "the panel that asks whether the user is sure");

        objects = 0;
        checkTheObjectsAreOnTheScreen(ui_confirmComponent, "the panel that asks whether the user is sure", &objects);
        printf("  the panel that asks whether the user is sure has %d objects\n", objects);

        harness_save("test/host/ui/out/layout-confirm.ppm");

        lv_obj_add_flag(ui_confirmComponent, LV_OBJ_FLAG_HIDDEN);
    }

    {
        lv_obj_clear_flag(ui_hmsComponent, LV_OBJ_FLAG_HIDDEN);

        lv_timer_handler();
        lv_refr_now(lv_disp_get_default());

        checkTheLayout(ui_hmsComponent, 0x000000, "the panel of the messages of the printer");

        objects = 0;
        checkTheObjectsAreOnTheScreen(ui_hmsComponent, "the panel of the messages of the printer", &objects);
        printf("  the panel of the messages of the printer has %d objects\n", objects);

        harness_save("test/host/ui/out/layout-hms.ppm");

        lv_obj_add_flag(ui_hmsComponent, LV_OBJ_FLAG_HIDDEN);
    }

    snprintf(what, sizeof(what), "every screen of the device was looked at");
    check(objects > 0, what);
}

// A problem that comes while the home screen is on the device.
//
// The device is on the home screen and a command is refused: the screen of
// the setup has to come over the home screen, so the user sees what went
// wrong. The memory of the device is small, so the panel has to be built in
// the place of the home screen and not on top of it.
static void test_a_problem_over_the_home_screen(void)
{
    printf("a problem over the home screen\n");

    ui_provision_close();

    // The home screen is the screen the device shows when nothing is wrong.
    loadScreen(0);
    lv_timer_handler();

    size_t home = harness_memory_used();

    printf("  the home screen uses %u bytes of the %u bytes of memory\n",
           (unsigned int)home, (unsigned int)uiMemory());

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    harnessProvisionOnNetwork = true;

    // A command is refused: the device has to say so on the screen.
    ui_provision_problem("THE COMMAND FAILED",
                          "the light of the chamber: THE INSTANCE DOES NOT ACCEPT THE KEY.");

    lv_timer_handler();

    check(ui_provision_is_open(),
          "the screen of the setup comes over the home screen when a command is refused");

    check(findByText(lv_layer_top(), "THE COMMAND FAILED") != NULL,
          "the words of the refusal are on the screen");

    check(findByText(lv_layer_top(), "THE INSTANCE DOES NOT ACCEPT THE KEY.") != NULL,
          "the reason of the refusal is on the screen");

    ui_provision_problem_clear();
    ui_provision_close();
    lv_timer_handler();

    // The home screen is thrown away: the memory of the device is given
    // back to the tests that come after.
    throwTheScreenAway();
    lv_timer_handler();
}

int main(int argc, char **argv)
{
    // The output has to appear at once, so a crash does not swallow it.
    setvbuf(stdout, NULL, _IONBF, 0);

    harness_watch_for_faults();

    harness_setup();

    // The events of the user interface need their numbers before any screen
    // is built, the way the device does it.
    harness_register_events();

    // The panels of the top layer of the device live for as long as the
    // device is on. The harness makes them now, the way the device makes
    // them when it starts.
    initTopLayer();

    // The memory of the device can be measured on its own. The theme of the
    // framework grows with every kind of object it has seen, so the numbers
    // are only the numbers of the device when the process starts with this
    // test and nothing else.
    if (argc > 1 && strcmp(argv[1], "memory") == 0)
    {
        test_the_memory_of_the_device();

        printf("%d checks, %d failures\n", checks, failures);

        harness_teardown();

        return failures == 0 ? 0 : 1;
    }

    // The layout of every screen is looked at first: the pool of the screen
    // is the pool of the device, and it is only big enough for one screen
    // and the panel that lies over it.
    test_the_layout_of_every_screen();

    test_the_screen();
    test_the_states();
    test_the_screen_on_the_network_of_the_user();
    test_the_screen_follows_the_network();
    test_over_the_settings_screen();
    test_the_cloud_of_the_device();
    test_the_choice_of_the_source();
    test_the_choice_of_the_material();
    test_the_screen_of_the_filament();
    test_the_light_of_the_chamber();
    test_the_slots_in_the_top_bar();
    test_the_status_reaches_the_screen();
    test_the_mark_of_the_code();
    test_the_objects_of_the_plate();
    test_the_editor_without_a_printer();
    test_the_portal_at_the_start_of_the_device();
    test_when_the_memory_is_full();
    test_a_long_name();
    test_the_room_the_code_needs();
    test_opening_and_closing_many_times();
    test_without_a_network();
    test_a_problem_over_the_home_screen();
    test_the_memory_of_the_device();
    test_closing();

    printf("%d checks, %d failures\n", checks, failures);

    harness_teardown();

    return failures == 0 ? 0 : 1;
}
