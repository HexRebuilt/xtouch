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

// The screen that is shown when the harness throws another one away.
static lv_obj_t *harnessBlankScreen = NULL;

// Throws a screen away, so the memory of the device is free again.
//
// The screen of the harness is shown first, because the framework does not
// like the screen that is shown to be thrown away.
static void forgetScreen(lv_obj_t **screen)
{
    if (harnessBlankScreen == NULL)
    {
        harnessBlankScreen = lv_obj_create(NULL);
    }

    lv_disp_load_scr(harnessBlankScreen);

    if (*screen != NULL)
    {
        lv_obj_del(*screen);
        *screen = NULL;
    }

    lv_timer_handler();
}

// The area of an object on the screen.
static void areaOf(lv_obj_t *object, lv_area_t *area)
{
    lv_obj_update_layout(object);
    lv_obj_get_coords(object, area);
}

// Every label of the screen, with the text it carries.
#define MAX_LABELS 32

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

// The worst case: the user opens the portal from the settings screen, so
// the screen of the portal lies over the settings screen and both of them
// have to fit in the memory of the device.
static void test_over_the_settings_screen(void)
{
    printf("the portal over the settings screen\n");

    ui_provision_close();

    // The device throws the screen the user came from away and builds the
    // next one in its place. The harness does the same, so the screen is
    // built the way the device builds it.
    ui_homeScreen = lv_obj_create(NULL);
    lv_obj_del(ui_homeScreen);

    ui_settingsScreen_screen_init();

    // The side bar belongs to the screen it is shown on. When it does not,
    // it hangs in the memory of a screen that is gone.
    check(lv_obj_get_parent(ui_sidebarComponent) == ui_settingsScreen,
          "the side bar belongs to the settings screen");

    lv_disp_load_scr(ui_settingsScreen);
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

    size_t total = harness_memory_used();

    printf("  both together use %u bytes of the %u bytes of memory\n",
           (unsigned int)total, (unsigned int)uiMemory());

    check(total < uiMemory(),
          "the portal and the settings screen fit in the memory of the device");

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

    // The settings screen is still whole.
    check(ui_settingsScreen != NULL, "the settings screen is still there");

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

    // What the framework itself takes before anything is shown.
    size_t baseline = harness_memory_used();

    printf("  the framework itself uses %u bytes\n", (unsigned int)baseline);

    // The panels of the top layer. They are built when the device starts
    // and stay there until it is switched off.
    lv_obj_t *confirm = ui_confirmPanel_create(lv_layer_top());
    lv_obj_add_flag(confirm, LV_OBJ_FLAG_HIDDEN);

    lv_obj_t *hms = ui_hmsPanel_create(lv_layer_top());
    lv_obj_add_flag(hms, LV_OBJ_FLAG_HIDDEN);

    lv_timer_handler();

    size_t permanent = harness_memory_used() - baseline;

    printf("  the panels of the top layer use %u bytes\n", (unsigned int)permanent);

    check(permanent < 8192, "the panels of the top layer leave room for a screen");

    // The screen of the home. It is the screen the device shows most of the
    // time.
    ui_homeScreen_screen_init();
    lv_disp_load_scr(ui_homeScreen);
    lv_timer_handler();

    size_t home = harness_memory_used() - baseline - permanent;

    printf("  the screen of the home uses %u bytes\n", (unsigned int)home);

    forgetScreen(&ui_homeScreen);

    // The screen of the filament with the editor of the AMS on top of it.
    // It is the biggest screen of the device.
    ui_homeScreen = lv_obj_create(NULL);
    lv_obj_del(ui_homeScreen);

    ui_filamentScreen_screen_init();
    lv_disp_load_scr(ui_filamentScreen);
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

    ui_homeScreen = lv_obj_create(NULL);
    lv_obj_del(ui_homeScreen);

    ui_settingsScreen_screen_init();
    lv_disp_load_scr(ui_settingsScreen);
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

    // The panels are taken away again, so the next test starts clean.
    lv_obj_del(confirm);
    lv_obj_del(hms);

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

    check(twice <= once + 64, "opening the screen again does not pile up memory");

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

    ui_introScreen_screen_init();
    lv_disp_load_scr(introScreen);
    lv_timer_handler();

    size_t intro = harness_memory_used();

    printf("  the screen of the introduction uses %u bytes\n", (unsigned int)intro);

    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    ui_provision_open(false);

    check(ui_provision_is_open(), "the portal opens over the screen of the introduction");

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

// A device that does not know who it is.
//
// The name of the network is made from the address of the device. When
// there is no address, there is no network to join and there is nothing to
// show.
static void test_without_a_network(void)
{
    printf("the screen without a network\n");

    ui_provision_close();

    const char *savedSsid = harnessProvisionSsid;

    harnessProvisionSsid = "";
    ui_provision_open(false);

    check(!ui_provision_is_open(), "the screen does not open without a network");

    // The screen is closed, so there is nothing to change.
    harnessProvisionState = XTOUCH_PROVISION_FAILED;
    ui_provision_update();

    check(!ui_provision_is_open(), "the screen stays closed when it is changed");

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
    ui_homeScreen = lv_obj_create(NULL);
    lv_obj_del(ui_homeScreen);

    ui_settingsScreen_screen_init();
    lv_disp_load_scr(ui_settingsScreen);
    lv_timer_handler();

    lv_obj_t *hidden = findByText(ui_settingsScreen, "No printer in the account");
    check(hidden == NULL || !isReallyVisible(hidden),
          "the row of the cloud is not shown without an account");

    // With an account the row shows the printer the device watches.
    strcpy(xTouchConfig.xTouchCloudEmail, "user@example.org");
    harnessCloudPaired = true;
    strcpy(harnessCloudName, "Printer of the user");

    forgetScreen(&ui_settingsScreen);

    ui_settingsScreen_screen_init();
    lv_disp_load_scr(ui_settingsScreen);
    lv_timer_handler();

    lv_obj_t *paired = findByText(ui_settingsScreen, "Printer of the user");
    check(paired != NULL && isReallyVisible(paired),
          "the settings screen shows the printer of the account");

    // The text of the row has to fit in the row: a name that is too long
    // goes on the next line, not over the edge of the screen. The row is at
    // the bottom of the list of the settings, so the user scrolls to it.
    strcpy(harnessCloudName, "A printer with a very long name indeed");

    forgetScreen(&ui_settingsScreen);

    ui_settingsScreen_screen_init();
    lv_disp_load_scr(ui_settingsScreen);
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

    ui_homeScreen = lv_obj_create(NULL);
    lv_obj_del(ui_homeScreen);

    ui_filamentScreen_screen_init();
    lv_disp_load_scr(ui_filamentScreen);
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

int main(int argc, char **argv)
{
    // The output has to appear at once, so a crash does not swallow it.
    setvbuf(stdout, NULL, _IONBF, 0);

    harness_watch_for_faults();

    harness_setup();

    // The events of the user interface need their numbers before any screen
    // is built, the way the device does it.
    harness_register_events();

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

    test_the_screen();
    test_the_states();
    test_over_the_settings_screen();
    test_the_cloud_of_the_device();
    test_the_choice_of_the_source();
    test_the_portal_at_the_start_of_the_device();
    test_when_the_memory_is_full();
    test_a_long_name();
    test_the_room_the_code_needs();
    test_opening_and_closing_many_times();
    test_without_a_network();
    test_the_memory_of_the_device();
    test_closing();

    printf("%d checks, %d failures\n", checks, failures);

    harness_teardown();

    return failures == 0 ? 0 : 1;
}
