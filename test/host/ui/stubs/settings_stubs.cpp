// The parts of the device the settings screen asks for, for the host.
//
// The harness builds the real settings screen of the device, so the memory
// the settings screen needs can be measured. The settings screen asks the
// device a few things; those are answered here.

#include "harness.h"
#include "lvgl.h"
#include "xtouch/types.h"
#include "xtouch/materials.h"

#include <stdio.h>

// The parts of the device that are written in C, so they are declared the
// same way here.
extern "C" {

// The state of the device the settings screen reads.
XTouchConfig xTouchConfig;

XTouchBambuStatus bambuStatus;
XtouchControlMode controlMode;
XTouchAmsFilamentSetting xTouchAmsFilamentSetting;
XTouchAmsSlotTarget xTouchAmsSlotTarget;

// The screens of the device.
lv_obj_t *introScreen;
lv_obj_t *introScreenIcon;
lv_obj_t *introScreenCaption;
lv_obj_t *ui_sidebarComponent;
lv_obj_t *ui_homeScreen;
lv_obj_t *ui_homeComponent;
lv_obj_t *ui_temperatureScreen;
lv_obj_t *ui_temperatureComponent;
lv_obj_t *ui_controlScreen;
lv_obj_t *ui_controlComponent;
lv_obj_t *ui_settingsScreen;
lv_obj_t *ui_settingsComponent;
lv_obj_t *ui_settingsBackLightPanelSlider;
lv_obj_t *ui_settingsTFTOFFSlider;
lv_obj_t *ui_settingsTFTOFFValue;
lv_obj_t *ui_settingsTFTInvertSwitch;
lv_obj_t *ui_settingsWOPSwitch;
lv_obj_t *ui_settingsTFTFlipSwitch;
lv_obj_t *ui_settings_auxFanSwitch;
lv_obj_t *ui_settings_chamberFanSwitch;
lv_obj_t *ui_settings_chamberSensorSwitch;
lv_obj_t *ui_settings_otaSwitch;
lv_obj_t *ui_confirmComponent;
lv_obj_t *ui_hmsComponent;
lv_obj_t *ui_mainStatusComponent;
lv_obj_t *ui_filamentScreen;
lv_obj_t *ui_filamentComponent;

// The kind of printer the device is talking to. The harness pretends it is
// a P1P, so every part of the settings screen shows.
bool xtouch_bblp_is_p1p() { return true; }
bool xtouch_bblp_is_p1Series() { return true; }
bool xtouch_bblp_is_x1() { return false; }
bool xtouch_bblp_is_x1s() { return false; }

// The parts of the settings screen that do something.
void onSettingsResetDevice(lv_event_t *e) { (void)e; }
void onSettingsNetwork(lv_event_t *e) { (void)e; }
void onSettingsCloud(lv_event_t *e) { (void)e; }
void onSettingsWOP(lv_event_t *e) { (void)e; }
void onSettingsAuxFan(lv_event_t *e) { (void)e; }
void onSettingsChamberFan(lv_event_t *e) { (void)e; }
void onSettingsChamberSensor(lv_event_t *e) { (void)e; }
void onSettingsBackLight(lv_event_t *e) { (void)e; }
void onSettingsTFTInvert(lv_event_t *e) { (void)e; }
void onSettingsTFTFlip(lv_event_t *e) { (void)e; }
void onSettingsOTA(lv_event_t *e) { (void)e; }

// The buttons of the side bar.
void onSidebarHome(lv_event_t *e) { (void)e; }
void onSidebarTemp(lv_event_t *e) { (void)e; }
void onSidebarControl(lv_event_t *e) { (void)e; }
void onSidebarNozzle(lv_event_t *e) { (void)e; }
void onSidebarSettings(lv_event_t *e) { (void)e; }

// The buttons of the screen of the controls.
void onControlUp(lv_event_t *e) { (void)e; }
void onControlDown(lv_event_t *e) { (void)e; }
void onControlLeft(lv_event_t *e) { (void)e; }
void onControlRight(lv_event_t *e) { (void)e; }
void onControlHome(lv_event_t *e) { (void)e; }
void onControlAxis(lv_event_t *e) { (void)e; }
void onControlRange(lv_event_t *e) { (void)e; }

// The nozzle of the home screen.
void onHomeNozzleTemp(lv_event_t *e) { (void)e; }
void onNozzleUp(lv_event_t *e) { (void)e; }
void onNozzleDown(lv_event_t *e) { (void)e; }
void onHomeBedTemp(lv_event_t *e) { (void)e; }
void onHomeControllerPlayPause(lv_event_t *e) { (void)e; }
void onHomeControllerStop(lv_event_t *e) { (void)e; }
void onHomeSpeedSelection(lv_event_t *e) { (void)e; }

// The time the print is going to take.
void _ui_seconds_to_timeleft(uint32_t seconds, char *ret)
{
    snprintf(ret, 12, "%02lu:%02lu", (unsigned long)(seconds / 60),
             (unsigned long)(seconds % 60));
}

void _ui_state_modify(lv_obj_t *target, int32_t state, int value)
{
    (void)target;
    (void)state;
    (void)value;
}

// The filament of the printer.
void onFilamentLoad(lv_event_t *e) { (void)e; }
void onFilamentUnload(lv_event_t *e) { (void)e; }

// The errors of the printer. The harness has no list of them.
bool xtouch_errors_deviceErrorHasDone(const char *key) { (void)key; return false; }
bool xtouch_errors_deviceErrorHasRetry(const char *key) { (void)key; return false; }
const char *xtouch_errors_getDeviceError(const char *key) { (void)key; return ""; }
const char *xtouch_errors_getHMSError(const char *key) { (void)key; return ""; }

// The hooks of the parts of the user interface. They do nothing on the
// device as well.
void ui_comp_sidebarComponent_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_homeComponent_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_temperatureComponent_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_controlComponent_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_settingsComponent_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_confirmPanel_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_hmsPanel_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_mainScreenStatus_create_hook(lv_obj_t *comp) { (void)comp; }
void ui_comp_filamentComponent_create_hook(lv_obj_t *comp) { (void)comp; }

// The part of the user interface that keeps the parts of a screen.
//
// The device gives this event a number of its own, so it does not run when
// something else happens. The number has to be a real one here as well: the
// number zero means "every event", which would ask for a child of the
// screen at the wrong moment.
uint32_t LV_EVENT_GET_COMP_CHILD;

void harness_register_events(void)
{
    LV_EVENT_GET_COMP_CHILD = lv_event_register_id();
}

typedef struct
{
    uint32_t child_idx;
    lv_obj_t *child;
} ui_comp_get_child_t;

void get_component_child_event_cb(lv_event_t *e)
{
    lv_obj_t **children = (lv_obj_t **)lv_event_get_user_data(e);
    ui_comp_get_child_t *info = (ui_comp_get_child_t *)lv_event_get_param(e);

    info->child = children[info->child_idx];
}

void del_component_child_event_cb(lv_event_t *e)
{
    lv_obj_t **children = (lv_obj_t **)lv_event_get_user_data(e);

    lv_mem_free(children);
}

// The part of a screen that asks for one of its children.
lv_obj_t *ui_comp_get_child(lv_obj_t *comp, uint32_t child_idx)
{
    ui_comp_get_child_t info;

    info.child = NULL;
    info.child_idx = child_idx;
    lv_event_send(comp, (lv_event_code_t)LV_EVENT_GET_COMP_CHILD, &info);

    return info.child;
}

// The library of the materials of the device.
//
// The part that needs the network is answered here: the harness has no
// network, and the built-in presets are the ones the device falls back on.
int xtouch_materials_refresh_remote(void) { return -1; }
void xtouch_materials_set_source(const char *url, const char *key)
{
    (void)url;
    (void)key;
}

// The settings of the source of the data are stored on the device; the
// harness has no filesystem for them.
void xtouch_datasource_save_config(void) {}

// The printer of the account of the user.
//
// The harness has no cloud, so the test tells the device whether it is
// paired with a printer. Without an account the device is never paired.
bool harnessCloudPaired = false;
char harnessCloudName[64] = "";

bool xtouch_cloud_paired(void) { return harnessCloudPaired; }
const char *xtouch_cloud_paired_name(void) { return harnessCloudName; }

} // extern "C"

// The screens of the device.
//
// The device throws the screen away and builds the next one in its place.
// The harness does the same, so the memory a screen needs is measured the
// way the device measures it.
//
// The screen of the home is the one the device shows most of the time. The
// screens of the temperature and of the control are built by the device
// itself, so the harness builds them itself too: every screen of the
// device has to fit in the pool of the screen, so every screen of the
// device is measured.
extern "C" {
} // extern "C"
