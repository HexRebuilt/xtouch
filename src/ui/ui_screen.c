#include "ui.h"
#include "ui_screen.h"

// The screens of the device.
//
// The device has one pool of memory for the screen, and a screen of the 2.8
// inch takes a good part of it. A new screen is therefore built in the place
// of the old one: the old one is thrown away first, and the new one is
// built in the memory it left.
//
// Throwing a screen away has two traps in it, and both of them take the
// device down when they are ignored:
//
//   The framework cannot draw without a screen. The screen that is showing
//   cannot be thrown away while it is showing, so an empty screen has to
//   take its place first.
//
//   The framework keeps a note of the screen it is going to load, and it
//   walks over that note the next time a screen is loaded. A note that
//   points at the memory of a screen that is not there any more is a note
//   that points at nothing.

// Forgets a part of a screen.
//
// The parts of a screen are kept in variables as well, and they point at the
// screen they are in. A variable that points at a screen that is not there
// any more is a trap: the device walks over the memory of a screen that the
// framework has given back.
static void ui_screen_forget_part(lv_obj_t **place, lv_obj_t *screen)
{
    if (*place != NULL && (*place)->parent == screen)
    {
        *place = NULL;
    }
}

// An empty screen takes the place of the screen that is showing.
//
// The empty screen is given back, so the caller can throw it away when the
// next screen is on the screen. Nothing is given back when there is no room
// for the empty screen: the screen that is showing stays, because a screen
// that is not what the user asked for is better than a device that falls
// over.
lv_obj_t *ui_screen_empty_takes_the_place(void)
{
    lv_disp_t *display = lv_disp_get_default();
    lv_obj_t *screen = lv_scr_act();

    // The note of the framework goes first.
    //
    // The note points at the screen that is showing, and the framework
    // walks over it the next time a screen is loaded. When the screen is
    // thrown away, the note has to go with it, or the framework walks over
    // the memory of a screen that is not there any more.
    if (display != NULL)
    {
        if (display->scr_to_load == screen)
        {
            display->scr_to_load = NULL;
        }
        if (display->prev_scr == screen)
        {
            display->prev_scr = NULL;
        }
    }

    lv_obj_t *empty = lv_obj_create(NULL);

    if (empty == NULL)
    {
        // There is no room for the empty screen. The screen that is showing
        // stays: a screen that is not what the user asked for is better than
        // a device that falls over.
        return NULL;
    }

    lv_disp_load_scr(empty);

    return empty;
}

// Throws a screen away.
//
// The screen has to be off the screen already: the framework cannot do
// without a screen.
//
// The notes of the framework go first. The framework keeps the screen it is
// going to load in a note, and it walks over that note the next time a
// screen is loaded. A note that points at a screen that is not there any
// more makes the framework walk over the memory of a screen that the memory
// of the chip has taken back.
//
// The variables of the device are emptied as well. They point at the screen
// that is going away, and the device has to know that the screen is gone: a
// variable that points at the memory of a screen that is not there any more
// takes the device down the next time it is used.
void ui_screen_throw_away(lv_obj_t *screen)
{
    if (screen == NULL)
    {
        return;
    }

    lv_disp_t *display = lv_disp_get_default();

    if (display != NULL)
    {
        if (display->scr_to_load == screen)
        {
            display->scr_to_load = NULL;
        }
        if (display->prev_scr == screen)
        {
            display->prev_scr = NULL;
        }
    }

    if (ui_homeScreen == screen)
    {
        ui_homeScreen = NULL;
    }
    if (ui_temperatureScreen == screen)
    {
        ui_temperatureScreen = NULL;
    }
    if (ui_controlScreen == screen)
    {
        ui_controlScreen = NULL;
    }
    if (ui_filamentScreen == screen)
    {
        ui_filamentScreen = NULL;
    }
    if (ui_settingsScreen == screen)
    {
        ui_settingsScreen = NULL;
    }
    if (introScreen == screen)
    {
        introScreen = NULL;
    }

    ui_screen_forget_part(&ui_sidebarComponent, screen);
    ui_screen_forget_part(&ui_homeComponent, screen);
    ui_screen_forget_part(&ui_temperatureComponent, screen);
    ui_screen_forget_part(&ui_controlComponent, screen);
    ui_screen_forget_part(&ui_filamentComponent, screen);
    ui_screen_forget_part(&ui_settingsComponent, screen);
    ui_screen_forget_part(&ui_mainStatusComponent, screen);
    ui_screen_forget_part(&introScreenIcon, screen);
    ui_screen_forget_part(&introScreenCaption, screen);

    lv_obj_del(screen);
}
