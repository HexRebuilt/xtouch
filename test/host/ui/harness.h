// The parts of the harness that the tests share.

#ifndef _XLCD_HOST_HARNESS_H
#define _XLCD_HOST_HARNESS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "lvgl.h"
#include "ui/ui_msgs.h"
#include "xtouch/provisioning.h"

#ifdef __cplusplus
extern "C" {
#endif

    // Checks something and keeps the count.
    void harness_check(bool condition, const char *what);
    void harness_check_int(long actual, long expected, const char *what);

    // The screen of the device is 320 by 240.
    void harness_setup(void);
    void harness_teardown(void);

    // Writes down where the harness fell over, so a fault can be found.
    void harness_watch_for_faults(void);

    // The memory the user interface has taken, the most it has taken and
    // the room it has left. The pool is the one of the device.
    size_t harness_memory_used(void);
    size_t harness_memory_peak(void);
    size_t harness_memory_free(void);

    void harness_memory_report(const char *what);

    // Takes memory away from the user interface, so it runs out of it.
    size_t harness_memory_squeeze(size_t bytes);

    // Holds on to a piece of memory, so the user interface has less of it.
    // The block is given back with harness_memory_release.
    void *harness_memory_hold(size_t bytes);
    void harness_memory_release(void *block);
    size_t harness_memory_held(void *block);

    // Takes memory away until the pool has at most the given number of
    // bytes left. The memory is held until it is given back with
    // harness_memory_release.
    void *harness_memory_squeeze_to(size_t bytes);

    // Writes the screen to a file, so the result can be looked at.
    void harness_save(const char *path);

    // The colour of a pixel of the screen, as it was drawn.
    bool harness_pixel(lv_coord_t x, lv_coord_t y, lv_color_t *color);

    // The number of pixels of the area that are not the given colour.
    //
    // This shows whether a piece of text is really on the screen: an
    // object can be there and still be hidden behind something else.
    int harness_count_different(const lv_area_t *area, lv_color_t color);

    // The function the display driver calls.
    void harness_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels);

    // Finds an object by the text it carries, or nothing.
    lv_obj_t *harness_find_text(lv_obj_t *parent, const char *text);

    // Counts the objects of the tree.
    int harness_count(lv_obj_t *parent);

    // The state of the portal, which the tests set.
    extern XTouchProvisionState harnessProvisionState;
    extern const char *harnessProvisionMessage;

    // The name and the password of the network, which the tests set.
    extern const char *harnessProvisionSsid;
    extern const char *harnessProvisionPassword;

    // The address of the portal and the network the device is on, which the
    // tests set. The device is on the network of the user when the tests say
    // so.
    extern const char *harnessProvisionUrl;
    extern const char *harnessProvisionNetwork;
    extern bool harnessProvisionOnNetwork;

    // The printer of the account of the user, which the tests set. The
    // harness has no cloud, so the test tells the device whether it is
    // paired with a printer or not.
    extern bool harnessCloudPaired;
    extern char harnessCloudName[64];

    // The screen of the provisioning portal. The header of the screen is not
    // used here, because it carries the whole user interface with it.
    void ui_provision_open(bool closable);
    void ui_provision_close(void);
    void ui_provision_update(void);
    bool ui_provision_is_open(void);

    // Says on the screen that something is wrong, and takes the words of the
    // problem away again.
    void ui_provision_problem(const char *title, const char *message);
    void ui_provision_problem_clear(void);

    // The room the code of the network needs for the given text.
    size_t ui_provision_code_room(size_t payloadLen);

    // The settings screen of the device. It is built as well, so the memory
    // of the screen under the portal can be measured.
    void ui_settingsScreen_screen_init(void);
    extern lv_obj_t *ui_settingsScreen;
    extern lv_obj_t *ui_sidebarComponent;
    extern lv_obj_t *ui_homeScreen;
    extern lv_obj_t *ui_filamentScreen;
    extern lv_obj_t *ui_filamentComponent;

    // The screen of the settings, with the light of the chamber in it.
    extern lv_obj_t *ui_settingsScreen;
    extern lv_obj_t *ui_settingsComponent;

    // The screen of the filament with the editor of the AMS on top of it.
    void ui_filamentScreen_screen_init(void);
    void ui_amsEditor_open(void);
    void ui_amsEditor_close(void);
    uint32_t ui_amsEditor_refusals(void);
    void ui_amsEditor_forget_refusals(void);

    // The screen of the home.
    void ui_homeScreen_screen_init(void);
    extern lv_obj_t *ui_homeComponent;

    // The panel of the objects of the plate.
    void ui_objectSkip_open(void);
    void ui_objectSkip_close(void);
    int ui_objectSkip_object_at(int x, int y);
    lv_obj_t *ui_objectSkip_plate(void);

    // The objects of the plate, which the test puts there itself: the
    // harness has no Bambuddy to ask.
    void harness_objects_place(int count, const int *ids, const float *x, const float *y);
    void harness_objects_bed(float width, float height);
    void harness_objects_answer(bool answers);
    void harness_objects_skip_goes_out(bool goesOut);
    void harness_objects_watch(void);

    // The finger of the user: a pointer whose place and whose state the
    // test decides.
    lv_indev_t *harness_finger(void);
    void harness_finger_at(int x, int y);
    void harness_finger_press(void);
    void harness_finger_release(void);
    void harness_finger_touch(int x, int y);

    // Moves the clock of the harness forward.
    void harness_advance(unsigned long milliseconds);

    // The screen of the temperatures and the screen of the controls. Every
    // screen of the device has to fit in the pool of the screen, so every
    // screen of the device is measured.
    void ui_temperatureScreen_screen_init(void);
    extern lv_obj_t *ui_temperatureScreen;
    void ui_controlScreen_screen_init(void);
    extern lv_obj_t *ui_controlScreen;

    // The strip of the slots in the top bar of the home screen and the
    // colours of the filaments that are in them.
    lv_obj_t *ui_home_ams_strip(void);
    void ui_home_update_ams(void);

    // The mark of the code of the page in the top bar of the home screen.
    lv_obj_t *ui_home_code_mark(void);

    // The screen of the introduction. The device shows it while it starts,
    // so the portal opens over it when the device has no network.
    void ui_introScreen_screen_init(void);
    extern lv_obj_t *introScreen;

    // The panels of the top layer of the device.
    lv_obj_t *ui_confirmPanel_create(lv_obj_t *parent);
    lv_obj_t *ui_hmsPanel_create(lv_obj_t *parent);
    extern lv_obj_t *ui_confirmComponent;
    extern lv_obj_t *ui_hmsComponent;

    // The font of the marks of the device. The test looks at the marks, so
    // it has to know which of them the font really has.
    LV_FONT_DECLARE(ui_font_xlcd);

    // Gives the events of the user interface their numbers, the way the
    // device does when it starts.
    void harness_register_events(void);

#ifdef __cplusplus
}
#endif

#endif
