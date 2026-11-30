#include <Arduino.h>
#include "types.h"

// The tray that feeds the print.
//
// The numbering is the one Bambu Studio uses: a regular AMS numbers its slots
// "ams_id * 4 + slot" (0-15), an AMS-HT its own unit id (128 and up), the
// external spool 254, or 255 for the second one of a dual-nozzle printer.
// 255 means "no spool" on a printer with a single external spool.
void xtouch_ams_parse_tray_now(int tray_now)
{
    // The raw value decides whether a spool is loaded at all, so it is kept.
    bambuStatus.m_tray_now = tray_now;

    if (tray_now >= 0 && tray_now < 16)
    {
        // Regular AMS: the unit id is in the high bits, the slot in the low.
        bambuStatus.m_ams_id = tray_now >> 2;
        bambuStatus.m_tray_id = tray_now & 0x3;
    }
    else if (tray_now == XTOUCH_AMS_EXTERNAL_DEPUTY_ID || tray_now == XTOUCH_AMS_EXTERNAL_MAIN_ID)
    {
        // The external spool is a virtual unit with its own id.
        bambuStatus.m_ams_id = tray_now;
        bambuStatus.m_tray_id = 0;
    }
    else
    {
        // An AMS-HT reports its own unit id and holds a single tray.
        bambuStatus.m_ams_id = tray_now;
        bambuStatus.m_tray_id = 0;
    }
}

void xtouch_ams_parse_status(int ams_status)
{
    bambuStatus.ams_status_sub = ams_status & 0xFF;
    int ams_status_main_int = (ams_status & 0xFF00) >> 8;
    if (ams_status_main_int == AMS_STATUS_MAIN_IDLE)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_IDLE;
    }
    else if (ams_status_main_int == AMS_STATUS_MAIN_FILAMENT_CHANGE)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_FILAMENT_CHANGE;
    }
    else if (ams_status_main_int == AMS_STATUS_MAIN_RFID_IDENTIFYING)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_RFID_IDENTIFYING;
    }
    else if (ams_status_main_int == AMS_STATUS_MAIN_ASSIST)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_ASSIST;
    }
    else if (ams_status_main_int == AMS_STATUS_MAIN_CALIBRATION)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_CALIBRATION;
    }
    else if (ams_status_main_int == AMS_STATUS_MAIN_SELF_CHECK)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_SELF_CHECK;
    }
    else if (ams_status_main_int == AMS_STATUS_MAIN_DEBUG)
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_DEBUG;
    }
    else
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_UNKNOWN;
    }
}

bool xtouch_has_ams() { return bambuStatus.ams_exist_bits != 0; }

bool xtouch_can_load_filament()
{
    bool result = false;
    if (!xtouch_has_ams())
        return true;

    if (bambuStatus.ams_status_main == AMS_STATUS_MAIN_IDLE && bambuStatus.hw_switch_state == 1 && bambuStatus.m_tray_now == 255)
    {
        return true;
    }
    return result;
}

bool xtouch_can_unload_filament()
{
    bool result = false;
    if (!xtouch_has_ams())
        return true;

    if (bambuStatus.ams_status_main == AMS_STATUS_MAIN_IDLE && bambuStatus.hw_switch_state == 1 && bambuStatus.m_tray_now == 255)
    {
        return true;
    }
    return result;
}
