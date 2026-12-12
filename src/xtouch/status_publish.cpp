// What the screen of the device is told about the printer.
//
// See status_publish.h for the story.

#include "status_publish.h"

#include "types.h"
#include "ui/ui_msgs.h"

// The framework of the screen.
//
// The header of the whole of the user interface is not used here: it holds
// the screens themselves, and a file that holds them may only be in one
// place. The framework of the screen and the messages of the screen are
// enough.
#if defined __has_include
#if __has_include("lvgl.h")
#include "lvgl.h"
#elif __has_include("lvgl/lvgl.h")
#include "lvgl/lvgl.h"
#else
#include "lvgl.h"
#endif
#else
#include "lvgl.h"
#endif

// The word of the change.
//
// The source of the status says that something has changed, and the task of
// the user takes the word and tells the screen.
static volatile bool xtouchStatusChanged = false;

void xtouch_status_changed(void)
{
    xtouchStatusChanged = true;
}

bool xtouch_status_take_the_change(void)
{
    if (!xtouchStatusChanged)
    {
        return false;
    }

    xtouchStatusChanged = false;
    return true;
}

// The screen is told with the values of the model.
//
// The temperatures are whole degrees, because the screen shows whole
// degrees: a number with a decimal point does not fit in the room of the
// label of the screen.
void xtouch_status_publish(void)
{
    XTOUCH_MESSAGE_DATA eventData;

    eventData.data = (unsigned long long)(int)bambuStatus.bed_temper;
    lv_msg_send(XTOUCH_ON_BED_TEMP, &eventData);

    eventData.data = (unsigned long long)(int)bambuStatus.bed_target_temper;
    lv_msg_send(XTOUCH_ON_BED_TARGET_TEMP, &eventData);

    eventData.data = (unsigned long long)(int)bambuStatus.nozzle_temper;
    lv_msg_send(XTOUCH_ON_NOZZLE_TEMP, &eventData);

    eventData.data = (unsigned long long)(int)bambuStatus.nozzle_target_temper;
    lv_msg_send(XTOUCH_ON_NOZZLE_TARGET_TEMP, &eventData);

    eventData.data = (unsigned long long)(int)bambuStatus.chamber_temper;
    lv_msg_send(XTOUCH_ON_CHAMBER_TEMP, &eventData);

    eventData.data = (unsigned long long)bambuStatus.wifi_signal;
    lv_msg_send(XTOUCH_ON_WIFI_SIGNAL, &eventData);

    eventData.data = (unsigned long long)bambuStatus.cooling_fan_speed;
    lv_msg_send(XTOUCH_ON_PART_FAN_SPEED, &eventData);

    eventData.data = (unsigned long long)bambuStatus.big_fan1_speed;
    lv_msg_send(XTOUCH_ON_PART_AUX_SPEED, &eventData);

    eventData.data = (unsigned long long)bambuStatus.big_fan2_speed;
    lv_msg_send(XTOUCH_ON_PART_CHAMBER_SPEED, &eventData);

    eventData.data = bambuStatus.chamberLed ? 1 : 0;
    lv_msg_send(XTOUCH_ON_LIGHT_REPORT, &eventData);

    // The state of the print is told with no number: the screen reads the
    // model of the printer for it. The message carries the layer, the
    // progress and the time that are left, and the speed of the print, which
    // the model holds as well.
    eventData.data = 0;
    lv_msg_send(XTOUCH_ON_PRINT_STATUS, &eventData);
}
