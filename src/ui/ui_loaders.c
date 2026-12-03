
#include <stdarg.h>
#include <stdio.h>

#include "ui.h"
#include "ui_msgs.h"

void sendMqttMsg(int message, uint32_t data)
{
    struct XTOUCH_MESSAGE_DATA eventData;
    eventData.data = data;
    lv_msg_send(message, &eventData);
}

void fillScreenData(int screen)
{
    switch (screen)
    {
    case 0:
        sendMqttMsg(XTOUCH_ON_BED_TEMP, bambuStatus.bed_temper);
        sendMqttMsg(XTOUCH_ON_BED_TARGET_TEMP, bambuStatus.bed_target_temper);
        sendMqttMsg(XTOUCH_ON_NOZZLE_TEMP, bambuStatus.nozzle_temper);
        sendMqttMsg(XTOUCH_ON_NOZZLE_TARGET_TEMP, bambuStatus.nozzle_target_temper);
        sendMqttMsg(XTOUCH_ON_LIGHT_REPORT, bambuStatus.chamberLed);
        sendMqttMsg(XTOUCH_ON_AMS, bambuStatus.ams);
        sendMqttMsg(XTOUCH_ON_PRINT_STATUS, 0);
        sendMqttMsg(XTOUCH_ON_CHAMBER_TEMP, bambuStatus.chamber_temper);
        break;
    case 1:
        sendMqttMsg(XTOUCH_ON_BED_TEMP, bambuStatus.bed_temper);
        sendMqttMsg(XTOUCH_ON_BED_TARGET_TEMP, bambuStatus.bed_target_temper);
        sendMqttMsg(XTOUCH_ON_NOZZLE_TEMP, bambuStatus.nozzle_temper);
        sendMqttMsg(XTOUCH_ON_NOZZLE_TARGET_TEMP, bambuStatus.nozzle_target_temper);
        sendMqttMsg(XTOUCH_ON_PART_FAN_SPEED, bambuStatus.cooling_fan_speed);
        sendMqttMsg(XTOUCH_ON_PART_AUX_SPEED, bambuStatus.big_fan1_speed);
        sendMqttMsg(XTOUCH_ON_PART_CHAMBER_SPEED, bambuStatus.big_fan2_speed);
        break;
    case 2:
        sendMqttMsg(XTOUCH_CONTROL_INC_SWITCH, controlMode.inc);
        break;
    case 3:
        sendMqttMsg(XTOUCH_ON_NOZZLE_TEMP, bambuStatus.nozzle_temper);
        break;
    }
}

// True while the intro screen is still on the device.
//
// The screen is taken away when the device comes up, and the text of a
// screen that is not there any more is a crash.
static bool introScreenAlive = false;

bool introScreenIsAlive(void)
{
    return introScreenAlive;
}

void introCaptionSet(const char *text)
{
    if (!introScreenAlive || introScreenCaption == NULL || text == NULL)
    {
        return;
    }

    lv_label_set_text(introScreenCaption, text);
}

void introCaptionSetFmt(const char *format, ...)
{
    if (!introScreenAlive || introScreenCaption == NULL || format == NULL)
    {
        return;
    }

    char text[96];
    va_list args;

    va_start(args, format);
    vsnprintf(text, sizeof(text), format, args);
    va_end(args);

    lv_label_set_text(introScreenCaption, text);
}

void loadScreen(int screen)
{
    xTouchConfig.currentScreenIndex = screen;

    // The intro screen is put on top of the screen that is showing.
    //
    // The screen of the display has to be there all the time, so it is not
    // taken away: the intro screen comes back over it when it is needed.
    if (screen == -1)
    {
        introScreenAlive = true;
        ui_introScreen_screen_init();
        lv_disp_load_scr(introScreen);
        return;
    }

    introScreenAlive = false;

    lv_obj_t *current = lv_scr_act();
    if (current != NULL)
    {
        lv_obj_clean(current);
        lv_obj_del(current);
    }

    switch (screen)
    {
    case 0:
        ui_homeScreen_screen_init();
        lv_disp_load_scr(ui_homeScreen);
        break;
    case 1:
        ui_temperatureScreen_screen_init();
        lv_disp_load_scr(ui_temperatureScreen);
        break;
    case 2:
        ui_controlScreen_screen_init();
        lv_disp_load_scr(ui_controlScreen);
        break;
    case 3:
        ui_filamentScreen_screen_init();
        lv_disp_load_scr(ui_filamentScreen);
        break;
    case 4:
        ui_settingsScreen_screen_init();
        lv_disp_load_scr(ui_settingsScreen);
        break;
    }

    fillScreenData(screen);

    if (screen >= 0 && screen < 5)
    {
        ui_sidebarComponent_set_active(screen);
    }
}

void initTopLayer()
{
    ui_confirmComponent = ui_confirmPanel_create(lv_layer_top());
    lv_obj_add_flag(ui_confirmComponent, LV_OBJ_FLAG_HIDDEN);
    ui_hmsComponent = ui_hmsPanel_create(lv_layer_top());
    lv_obj_add_flag(ui_hmsComponent, LV_OBJ_FLAG_HIDDEN);
}