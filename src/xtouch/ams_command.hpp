#ifndef _XLCD_AMS_COMMAND
#define _XLCD_AMS_COMMAND

// The commands that write to the AMS.
//
// They are built here, away from the MQTT layer, so the addressing can be
// checked on the host (test/native/ams_parse_test.cpp). A wrong ams_id or
// slot_id writes the filament of one slot to another, which is the kind of
// mistake that only shows up on the printer.

#include <ArduinoJson.h>
#include <string.h>
#include "types.h"

// Builds the "ams_filament_setting" command.
//
// The addressing follows what Bambu Studio sends
// (DeviceManager.cpp::command_ams_filament_settings): a physical AMS uses
// ams_id for the unit and the local slot index for both slot_id and tray_id,
// while the external spool is a virtual unit addressed by ams_id 255 (main)
// or 254 (deputy) with tray_id 254.
//
// Returns the length of the message, or 0 when it did not fit.
static inline int xtouch_ams_build_filament_setting(char *buffer, size_t size,
                                                    const char *sequenceId,
                                                    int amsId, int slotId,
                                                    const char *trayInfoIdx,
                                                    const char *trayType,
                                                    const char *trayColor,
                                                    const char *trayIdName,
                                                    const char *settingId,
                                                    int nozzleTempMin, int nozzleTempMax)
{
    DynamicJsonDocument json(512);

    bool isExternal = (amsId >= XTOUCH_AMS_EXTERNAL_DEPUTY_ID);

    json["print"]["command"] = "ams_filament_setting";
    json["print"]["sequence_id"] = sequenceId != NULL ? sequenceId : "";
    json["print"]["ams_id"] = amsId;
    json["print"]["slot_id"] = isExternal ? 0 : slotId;
    json["print"]["tray_id"] = isExternal ? XTOUCH_AMS_EXTERNAL_TRAY_ID : slotId;
    json["print"]["tray_info_idx"] = trayInfoIdx != NULL ? trayInfoIdx : "";
    json["print"]["tray_type"] = trayType != NULL ? trayType : "";
    json["print"]["tray_color"] = trayColor != NULL ? trayColor : "FFFFFFFF";
    json["print"]["nozzle_temp_min"] = nozzleTempMin;
    json["print"]["nozzle_temp_max"] = nozzleTempMax;

    // The name and the setting id are optional: the printer accepts the
    // command without them.
    if (trayIdName != NULL && trayIdName[0] != '\0')
    {
        json["print"]["tray_id_name"] = trayIdName;
    }

    if (settingId != NULL && settingId[0] != '\0')
    {
        json["print"]["setting_id"] = settingId;
    }

    size_t written = serializeJson(json, buffer, size);
    return written == 0 ? 0 : (int)written;
}

// Builds the "ams_change_filament" command, which loads a slot.
//
// The target is the flat tray number (ams_id * 4 + slot); the external spool
// uses the reserved target 255.
//
// Returns the length of the message, or 0 when it did not fit.
static inline int xtouch_ams_build_load_slot(char *buffer, size_t size,
                                              const char *sequenceId,
                                              int amsId, int slotId)
{
    DynamicJsonDocument json(320);

    bool isExternal = (amsId >= XTOUCH_AMS_EXTERNAL_DEPUTY_ID);
    int target = isExternal ? XTOUCH_AMS_EXTERNAL_MAIN_ID : (amsId * XTOUCH_AMS_MAX_TRAYS + slotId);

    // The printer heats to the middle of the temperature range of the slot.
    int temp = 210;
    if (!isExternal)
    {
        for (int index = 0; index < bambuStatus.ams_unit_count; index++)
        {
            XTouchAmsUnit *unit = &bambuStatus.ams_units[index];
            if (unit->id != amsId)
            {
                continue;
            }

            if (slotId >= 0 && slotId < XTOUCH_AMS_MAX_TRAYS)
            {
                XTouchAmsTray *tray = &unit->trays[slotId];
                if (tray->nozzle_temp_max > 0)
                {
                    temp = (tray->nozzle_temp_min + tray->nozzle_temp_max) / 2;
                }
            }
            break;
        }
    }

    json["print"]["command"] = "ams_change_filament";
    json["print"]["sequence_id"] = sequenceId != NULL ? sequenceId : "";
    json["print"]["ams_id"] = amsId;
    json["print"]["slot_id"] = isExternal ? XTOUCH_AMS_EXTERNAL_MAIN_ID : slotId;
    json["print"]["target"] = target;
    json["print"]["curr_temp"] = 0;
    json["print"]["tar_temp"] = temp;

    size_t written = serializeJson(json, buffer, size);
    return written == 0 ? 0 : (int)written;
}

#endif
