// The harness of the user interface.
//
// It runs the very same code the device runs, on the host, and looks at what
// the user would see: where every piece of text stands, whether anything
// hangs over the edge of the screen, whether two pieces of text lie on top
// of each other and how much of the memory of the screen the user interface
// needs.
//
// The screen of the device is 320 by 240 pixels, turned on its side.

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <execinfo.h>
#include <signal.h>
#include <unistd.h>

#include "lvgl.h"

#include "harness.h"

// The frame of the harness.
static lv_color_t harnessFrame[320 * 240];

static int failures = 0;
static int checks = 0;

// When the screen falls over, the place of the fault is written down.
//
// The handler runs on a stack of its own, so it still works when the stack
// of the program is full.
static void harness_on_fault(int number, siginfo_t *info, void *context)
{
    (void)context;

    void *frames[64];
    int count = backtrace(frames, 64);

    fprintf(stderr, "\nthe harness fell over (signal %d, address %p)\n",
            number, info != NULL ? info->si_addr : NULL);
    fflush(stderr);

    backtrace_symbols_fd(frames, count, 2);

    _exit(128 + number);
}

void harness_watch_for_faults(void)
{
    // The stack of the signal handler.
    //
    // The size of the stack of a signal is not the same on every system,
    // and on the newer systems it is not even a number the compiler knows.
    // A stack of a fixed size is used instead, so the harness builds
    // everywhere.
    static char stack[64 * 1024];
    stack_t alternate;

    alternate.ss_sp = stack;
    alternate.ss_size = sizeof(stack);
    alternate.ss_flags = 0;

    sigaltstack(&alternate, NULL);

    struct sigaction action;

    memset(&action, 0, sizeof(action));
    action.sa_sigaction = harness_on_fault;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;

    sigaction(SIGSEGV, &action, NULL);
    sigaction(SIGBUS, &action, NULL);
    sigaction(SIGABRT, &action, NULL);
}

void harness_check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

void harness_check_int(long actual, long expected, const char *what)
{
    checks++;
    if (actual != expected)
    {
        failures++;
        printf("  FAIL  %s (got %ld, expected %ld)\n", what, actual, expected);
    }
}

// The memory the user interface has taken.
//
// The framework keeps the pool of the device, so the numbers here are the
// numbers of the device.
size_t harness_memory_used(void)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.total_size - monitor.free_size;
}

// The most memory the user interface has taken at the same time.
size_t harness_memory_peak(void)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.max_used;
}

// The memory the user interface has left.
size_t harness_memory_free(void)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    return monitor.free_size;
}

// What the pool of the framework looks like right now.
//
// The numbers of the pool are told apart: the room that is left in one
// piece is the room a big object can take, the room that is left in all is
// the room everything can take. The device needs both: the shadow of the
// screen is one big piece, the texts of the screen are many small ones.
void harness_memory_report(const char *what)
{
    lv_mem_monitor_t monitor;

    lv_mem_monitor(&monitor);

    printf("  [%s] the pool has %u bytes: %u used, %u free (%u in one piece, %u pieces)\n",
           what,
           (unsigned int)monitor.total_size,
           (unsigned int)(monitor.total_size - monitor.free_size),
           (unsigned int)monitor.free_size,
           (unsigned int)monitor.free_biggest_size,
           (unsigned int)monitor.free_cnt);
}

// Takes memory away from the user interface, so it runs out of it.
//
// This is how the harness brings the device to the edge: the code that
// guards itself against a full memory has to work under the same pressure.
size_t harness_memory_squeeze(size_t bytes)
{
    void *block = harness_memory_hold(bytes);

    if (block == NULL)
    {
        return 0;
    }

    // The block is kept, so the memory stays taken.
    return bytes;
}

// The pieces of memory the harness holds on to.
//
// The pool of the framework is not one big block, so a big request may not
// fit in it. The memory is therefore taken in pieces.
#define HARNESS_HOLD_MAX 512
#define HARNESS_HOLD_CHUNK 512

typedef struct
{
    size_t count;
    size_t bytes;
    void *blocks[HARNESS_HOLD_MAX];
} HarnessHold;

// Holds on to a piece of the memory of the user interface.
//
// Returns nothing when not even one piece fits in the pool.
void *harness_memory_hold(size_t bytes)
{
    HarnessHold *hold = (HarnessHold *)lv_mem_alloc(sizeof(HarnessHold));

    if (hold == NULL)
    {
        return NULL;
    }

    hold->count = 0;
    hold->bytes = 0;

    while (hold->bytes < bytes && hold->count < HARNESS_HOLD_MAX)
    {
        size_t want = bytes - hold->bytes;

        if (want > HARNESS_HOLD_CHUNK)
        {
            want = HARNESS_HOLD_CHUNK;
        }

        void *block = lv_mem_alloc(want);

        if (block == NULL)
        {
            break;
        }

        hold->blocks[hold->count++] = block;
        hold->bytes += want;
    }

    if (hold->bytes == 0)
    {
        lv_mem_free(hold);
        return NULL;
    }

    return hold;
}

// The number of bytes the harness holds on to.
size_t harness_memory_held(void *block)
{
    if (block == NULL)
    {
        return 0;
    }

    return ((HarnessHold *)block)->bytes;
}

// Gives the memory back to the user interface.
void harness_memory_release(void *block)
{
    if (block == NULL)
    {
        return;
    }

    HarnessHold *hold = (HarnessHold *)block;

    for (size_t i = 0; i < hold->count; i++)
    {
        lv_mem_free(hold->blocks[i]);
    }

    lv_mem_free(hold);
}

// Takes memory away until the pool has at most the given number of bytes
// left.
//
// The memory is held until it is given back with harness_memory_release, so
// the test can bring the device to the edge and let it breathe again.
//
// Returns the handle of the memory that is held, or nothing when the pool
// could not be emptied any further.
void *harness_memory_squeeze_to(size_t bytes)
{
    HarnessHold *hold = (HarnessHold *)lv_mem_alloc(sizeof(HarnessHold));

    if (hold == NULL)
    {
        return NULL;
    }

    hold->count = 0;
    hold->bytes = 0;

    while (harness_memory_free() > bytes && hold->count < HARNESS_HOLD_MAX)
    {
        size_t want = harness_memory_free() - bytes;
        size_t chunk = HARNESS_HOLD_CHUNK;
        void *block = NULL;

        // The pool of the framework is not one big block, so the pieces
        // get smaller until one of them fits. Otherwise the last piece of
        // the pool is never taken and the test misses the edge.
        while (chunk >= 64)
        {
            size_t take = want < chunk ? want : chunk;

            block = lv_mem_alloc(take);

            if (block != NULL)
            {
                break;
            }

            chunk /= 2;
        }

        if (block == NULL)
        {
            break;
        }

        hold->blocks[hold->count++] = block;
        hold->bytes += (want < chunk) ? want : chunk;
    }

    if (hold->bytes == 0)
    {
        lv_mem_free(hold);
        return NULL;
    }

    return hold;
}

// Finds an object by the text it carries.
lv_obj_t *harness_find_text(lv_obj_t *parent, const char *text)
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

        lv_obj_t *found = harness_find_text(child, text);

        if (found != NULL)
        {
            return found;
        }
    }

    return NULL;
}

// Counts the objects of the tree.
int harness_count(lv_obj_t *parent)
{
    int total = 1;
    uint32_t children = lv_obj_get_child_cnt(parent);

    for (uint32_t i = 0; i < children; i++)
    {
        total += harness_count(lv_obj_get_child(parent, i));
    }

    return total;
}

// The state of the portal is set by the tests.
XTouchProvisionState harnessProvisionState = XTOUCH_PROVISION_IDLE;
const char *harnessProvisionMessage = "";

// The name and the password of the network are set by the tests.
const char *harnessProvisionSsid = "XTouch-C2D3E4F5";
const char *harnessProvisionPassword = "K7M2P9QR";

// The address of the portal and the network the device is on. The tests
// decide whether the device is on the network of the user.
const char *harnessProvisionUrl = "https://192.168.4.1/";
const char *harnessProvisionNetwork = "XTouch-C2D3E4F5";
bool harnessProvisionOnNetwork = false;

XTouchProvisionState xtouch_provision_state(void)
{
    return harnessProvisionState;
}

const char *xtouch_provision_message(void)
{
    return harnessProvisionMessage;
}

const char *xtouch_provision_ssid(void)
{
    return harnessProvisionSsid;
}

const char *xtouch_provision_password(void)
{
    return harnessProvisionPassword;
}

bool xtouch_provision_url(char *out, size_t len)
{
    if (out == NULL || len == 0)
    {
        return false;
    }

    snprintf(out, len, "%s", harnessProvisionUrl);
    return true;
}

bool xtouch_provision_network(char *out, size_t len)
{
    if (out == NULL || len == 0)
    {
        return false;
    }

    snprintf(out, len, "%s", harnessProvisionNetwork);
    return true;
}

bool xtouch_provision_on_network(void)
{
    return harnessProvisionOnNetwork;
}

// The name of the network of the device and its password.
//
// The device makes them from the number of the chip, so they are always
// there. The harness makes them the same way the device does, so the screen
// of a device that is set up can be looked at.
bool xtouch_provision_identity(char *ssid, size_t ssidLen, char *password, size_t passwordLen)
{
    if (ssid == NULL || ssidLen == 0 || password == NULL || passwordLen == 0)
    {
        return false;
    }

    snprintf(ssid, ssidLen, "XTouch-C2D3E4F5");
    snprintf(password, passwordLen, "K7M2P9QR");

    return true;
}

bool xtouch_provision_saved(void)
{
    return false;
}

bool xtouch_provision_start(void)
{
    harnessProvisionState = XTOUCH_PROVISION_RUNNING;
    return true;
}

void xtouch_provision_stop(void)
{
    harnessProvisionState = XTOUCH_PROVISION_IDLE;
}

// The screen of the device.
static void harness_display_init(void)
{
    static lv_disp_draw_buf_t drawBuffer;
    static lv_color_t buffer[320 * 40];

    lv_disp_draw_buf_init(&drawBuffer, buffer, NULL, sizeof(buffer) / sizeof(buffer[0]));

    static lv_disp_drv_t displayDriver;
    lv_disp_drv_init(&displayDriver);
    displayDriver.hor_res = 320;
    displayDriver.ver_res = 240;
    displayDriver.draw_buf = &drawBuffer;
    displayDriver.flush_cb = harness_flush;
    lv_disp_drv_register(&displayDriver);

    // The theme of the device, the very same one the device puts on its
    // screen when it starts: the dark one. The framework puts a light
    // theme on the screen by itself, so the dark one has to be put there
    // after it. Without it the objects of the harness have other colours
    // than the objects of the device, and a screen that looks right in the
    // harness can be wrong on the device.
    lv_disp_t *display = lv_disp_get_default();
    lv_theme_t *theme = lv_theme_default_init(display,
                                              lv_palette_main(LV_PALETTE_BLUE),
                                              lv_palette_main(LV_PALETTE_RED),
                                              true, LV_FONT_DEFAULT);
    lv_disp_set_theme(display, theme);
}

// Writes the screen to a file, so the result can be looked at.
//
// The framework keeps its colours in the format of the device, which is
// five bits of red, six of green and five of blue. A picture wants eight
// bits of each, so the bits are spread out.
void harness_save(const char *path)
{
    FILE *file = fopen(path, "wb");

    if (file == NULL)
    {
        return;
    }

    fprintf(file, "P6\n320 240\n255\n");

    for (int i = 0; i < 320 * 240; i++)
    {
        uint8_t rgb[3];

        rgb[0] = (uint8_t)((harnessFrame[i].ch.red << 3) | (harnessFrame[i].ch.red >> 2));
        rgb[1] = (uint8_t)((harnessFrame[i].ch.green << 2) | (harnessFrame[i].ch.green >> 4));
        rgb[2] = (uint8_t)((harnessFrame[i].ch.blue << 3) | (harnessFrame[i].ch.blue >> 2));

        fwrite(rgb, 1, 3, file);
    }

    fclose(file);
}

// The screen of the device is 320 by 240, turned on its side.
void harness_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    for (int y = area->y1; y <= area->y2; y++)
    {
        for (int x = area->x1; x <= area->x2; x++)
        {
            // The framework should never ask for a part of the screen that
            // is not there. When it does, the harness says so and keeps the
            // picture whole instead of walking over other memory.
            if (x < 0 || y < 0 || x >= 320 || y >= 240)
            {
                fprintf(stderr, "the framework asked for the part of the screen %d,%d\n", x, y);
                continue;
            }

            harnessFrame[y * 320 + x] = pixels[(y - area->y1) * (area->x2 - area->x1 + 1) + (x - area->x1)];
        }
    }

    lv_disp_flush_ready(driver);
}

// The colour of a pixel of the screen, as it was drawn.
bool harness_pixel(lv_coord_t x, lv_coord_t y, lv_color_t *color)
{
    if (x < 0 || y < 0 || x >= 320 || y >= 240)
    {
        return false;
    }

    *color = harnessFrame[y * 320 + x];

    return true;
}

// The number of pixels of the area that are not the given colour.
//
// This shows whether a piece of text is really on the screen: an object
// can be there and still be hidden behind something else.
int harness_count_different(const lv_area_t *area, lv_color_t color)
{
    int different = 0;

    for (lv_coord_t y = area->y1; y <= area->y2; y++)
    {
        for (lv_coord_t x = area->x1; x <= area->x2; x++)
        {
            lv_color_t pixel;

            if (!harness_pixel(x, y, &pixel))
            {
                continue;
            }

            if (pixel.full != color.full)
            {
                different++;
            }
        }
    }

    return different;
}

void harness_setup(void)
{
    lv_init();
    harness_display_init();
}

void harness_teardown(void)
{
    // The framework of this version has no way to shut down, so the screen
    // is only emptied.
    lv_obj_clean(lv_layer_top());
}

// The finger of the user.
//
// The harness has no screen to touch, so the finger is made here: a pointer
// whose place and whose state the test decides. The framework does the rest,
// so a touch in the test is a touch in the device.
static lv_indev_t *harnessFinger = NULL;
static lv_point_t harnessFingerPoint;
static lv_indev_state_t harnessFingerState = LV_INDEV_STATE_RELEASED;

static void harness_read_finger(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    (void)driver;

    data->point = harnessFingerPoint;
    data->state = harnessFingerState;
}

lv_indev_t *harness_finger(void)
{
    if (harnessFinger == NULL)
    {
        static lv_indev_drv_t driver;

        lv_indev_drv_init(&driver);
        driver.type = LV_INDEV_TYPE_POINTER;
        driver.read_cb = harness_read_finger;

        harnessFinger = lv_indev_drv_register(&driver);
    }

    return harnessFinger;
}

void harness_finger_at(int x, int y)
{
    harnessFingerPoint.x = x;
    harnessFingerPoint.y = y;
}

void harness_finger_press(void)
{
    harnessFingerState = LV_INDEV_STATE_PRESSED;
}

void harness_finger_release(void)
{
    harnessFingerState = LV_INDEV_STATE_RELEASED;
}

// A touch of the finger at the place that is given.
//
// The framework reads the finger every thirty milliseconds, so the clock of
// the framework is moved for the touch to happen: a touch in the test is a
// touch in the device, and not a message that is made up.
void harness_finger_touch(int x, int y)
{
    harness_finger();

    harnessFingerPoint.x = x;
    harnessFingerPoint.y = y;
    harnessFingerState = LV_INDEV_STATE_PRESSED;

    harness_advance(50);
    lv_timer_handler();

    harnessFingerState = LV_INDEV_STATE_RELEASED;

    harness_advance(50);
    lv_timer_handler();
}