#ifndef _XLCD_DATASOURCE_FILTER
#define _XLCD_DATASOURCE_FILTER

// The room of the filter of the answer of the instance.
//
// The filter holds the keys the device reads and nothing else, so the room
// is small. Every key that is added to the filter has to be paid for, and
// the test on the host says whether it fits.
#define XTOUCH_DATASOURCE_FILTER_ROOM 2048

// The keys of the answer of BambuBuddy that the device reads.
//
// The answer of the instance carries the whole of the state of the printer:
// sixty fields and more, and the inventory of every unit of the AMS with
// every slot of it. The device reads a handful of them, and the room of the
// chip does not hold the whole answer: the answer of a printer with four
// units of the AMS is twice as big as the answer of a printer with one, and
// the room of the chip is the same for both.
//
// The filter is what keeps the rest of the answer out of the document. It is
// the same instrument as the filter of the message of the printer
// (mqtt_filter.hpp), and it is built the same way.
//
// The filter is here, away from the source, so the room it takes can be
// checked on the host (test/native/datasource_filter_test.cpp). The room of
// the filter is small, and every key that is added to it has to be paid for.
//
// Returns true when the filter did not fit.
static inline bool xtouch_datasource_fill_filter(JsonDocument &filter)
{
    // The state of the printer.
    const char *rootKeys[] = {
        "state", "name", "printer_name", "model", "current_print",
        "progress", "remaining_time", "layer_num", "total_layers",
        "wifi_signal", "chamber_light", "speed_level",
        "cooling_fan_speed", "big_fan1_speed", "big_fan2_speed",
        "tray_now", "tray_exist_bits", "ams_status", "ams_status_main",
        "hw_switch_state", "printer_serial",
    };

    for (size_t i = 0; i < sizeof(rootKeys) / sizeof(rootKeys[0]); i++)
    {
        filter[rootKeys[i]] = true;
    }

    // The temperatures of the printer.
    JsonObject temperatures = filter.createNestedObject("temperatures");

    const char *temperatureKeys[] = {
        "bed", "bed_target", "nozzle", "nozzle_target", "chamber",
    };

    for (size_t i = 0; i < sizeof(temperatureKeys) / sizeof(temperatureKeys[0]); i++)
    {
        temperatures[temperatureKeys[i]] = true;
    }

    // The units of the AMS.
    //
    // The answer of BambuBuddy has the units in an array, and the filter of
    // an array is the filter of its first place: the reader of the answer
    // uses it for every place of the array.
    JsonArray ams = filter.createNestedArray("ams");
    JsonObject unit = ams.add().to<JsonObject>();

    unit["id"] = true;
    unit["humidity"] = true;
    unit["temp"] = true;

    // The slots of the unit are an array as well.
    JsonArray trays = unit.createNestedArray("tray");
    JsonObject slot = trays.add().to<JsonObject>();

    // The fields of a slot that the device reads.
    const char *slotKeys[] = {
        "id", "remain", "k", "tray_type", "tray_color", "tray_info_idx",
        "tray_sub_brands", "nozzle_temp_min", "nozzle_temp_max", "exists",
    };

    for (size_t i = 0; i < sizeof(slotKeys) / sizeof(slotKeys[0]); i++)
    {
        slot[slotKeys[i]] = true;
    }

    // The spool outside the AMS is an array of slots as well.
    JsonArray spool = filter.createNestedArray("vt_tray");
    JsonObject external = spool.add().to<JsonObject>();

    for (size_t i = 0; i < sizeof(slotKeys) / sizeof(slotKeys[0]); i++)
    {
        external[slotKeys[i]] = true;
    }

    return filter.overflowed();
}

#endif
