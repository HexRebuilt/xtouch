#ifndef _XLCD_MQTT_FILTER
#define _XLCD_MQTT_FILTER

// The keys of the message of the printer that the device reads.
//
// The printer sends the whole of its state in every message: seven
// kilobytes of it, of which the device reads a handful of keys. The filter
// is what keeps the rest of the message out of the document.
//
// The filter is here, away from the MQTT layer, so the room it takes can be
// checked on the host (test/native/objects_test.cpp). The room of the filter
// is small, and every key that is added to it has to be paid for.
//
// Returns true when the filter did not fit.
static inline bool xtouch_mqtt_fill_filter(JsonDocument &filter)
{
    // The state of the print itself.
    JsonObject print = filter.createNestedObject("print");

    const char *printKeys[] = {
        "command", "print_type", "home_flag", "hw_switch_state", "mc_remaining_time",
        "mc_percent", "mc_print_sub_stage", "mc_print_stage", "mc_print_error_code",
        "mc_print_line_number", "print_error", "printer_type", "subtask_name",
        "layer_num", "total_layer_num", "gcode_state", "queue_number", "task_id",
        "gcode_file", "gcode_file_prepare_percent", "project_id", "profile_id",
        "subtask_id", "bed_temper", "bed_target_temper", "frame_temper",
        "nozzle_temper", "nozzle_target_temper", "chamber_temper", "wifi_signal",
        "fan_gear", "cooling_fan_speed", "big_fan1_speed", "big_fan2_speed",
        "spd_lvl", "spd_mag", "lights_report", "nozzle_diameter", "ipcam",
        "hms", "vt_tray", "ams",
        // The objects of the plate that are skipped, and the bits of what the
        // printer can do. The bit forty-nine of the second one says that the
        // printer can skip objects.
        "s_obj", "fun",
    };

    for (size_t i = 0; i < sizeof(printKeys) / sizeof(printKeys[0]); i++)
    {
        print[printKeys[i]] = true;
    }

    // The camera and the ipcam come in messages of their own.
    filter.createNestedObject("camera")["*"] = true;
    filter.createNestedObject("ipcam")["*"] = true;

    // A Bambuddy puts the ams at the root of the message, where the printer
    // puts it under the print.
    filter.createNestedObject("ams")["*"] = true;
    filter.createNestedObject("vt_tray")["*"] = true;
    filter["ams_status"] = true;

    return filter.overflowed();
}

#endif
