// The filter of the answer of BambuBuddy.
//
// The answer of the instance carries the whole of the state of the printer,
// and the room of the chip does not hold it as it is. The filter is what
// keeps the fields the device does not read out of the reader, and the
// reader is what the device reads the state of the printer from.
//
// The test reads an answer of the shape of the answer of the instance
// through the filter, and checks that the fields the device reads are there
// and that the ones it does not read are gone.

#include <ArduinoJson.h>

#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/datasource_filter.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAILED: %s\n", what);
    }
}

// The answer of the instance, cut to the size of a test.
//
// It has the fields the device reads and the fields it does not read, and
// the units of the AMS are an array of objects with an array of slots in
// them, the way the instance sends them.
static const char *theAnswer =
    "{"
    "\"id\":42,"
    "\"name\":\"The printer of the user\","
    "\"state\":\"RUNNING\","
    "\"current_print\":\"the thing of the user.gcode\","
    "\"printer_name\":\"P1S\","
    "\"model\":\"P1S\","
    "\"progress\":42.5,"
    "\"remaining_time\":1337,"
    "\"layer_num\":120,"
    "\"total_layers\":300,"
    "\"wifi_signal\":-58,"
    "\"chamber_light\":true,"
    "\"speed_level\":2,"
    "\"cooling_fan_speed\":100,\"big_fan1_speed\":3000,\"big_fan2_speed\":3000,"
    "\"tray_now\":2,"
    "\"tray_exist_bits\":\"f\","
    "\"ams_status\":2,"
    "\"hw_switch_state\":1,"
    "\"printer_serial\":\"01P00A380200138\","
    "\"temperatures\":{\"bed\":60,\"bed_target\":60,\"nozzle\":220,\"nozzle_target\":220,"
    "\"chamber\":35,\"nozzle_history\":[1,2,3]},"
    "\"ams\":["
    "{\"id\":0,\"humidity\":4,\"temp\":28,\"is_ams_ht\":false,\"serial_number\":\"X\","
    "\"dry_time\":0,\"dry_status\":0,\"dryer_slots\":[],"
    "\"tray\":["
    "{\"id\":0,\"remain\":100,\"k\":0,\"tray_type\":\"PLA\",\"tray_color\":\"FF0000\","
    "\"tray_info_idx\":\"GFL99\",\"tray_sub_brands\":\"PLA Basic\","
    "\"nozzle_temp_min\":190,\"nozzle_temp_max\":240,"
    "\"tag_uid\":\"abc\",\"tray_uuid\":\"def\",\"drying_temp\":45,\"state\":0,\"exists\":true},"
    "{\"id\":1,\"remain\":80,\"k\":1,\"tray_type\":\"ABS\",\"tray_color\":\"00FF00\","
    "\"tray_info_idx\":\"GFB99\",\"nozzle_temp_min\":230,\"nozzle_temp_max\":270,"
    "\"tag_uid\":\"ghi\",\"tray_uuid\":\"jkl\",\"drying_temp\":45,\"state\":0,\"exists\":false}"
    "]}"
    "],"
    "\"vt_tray\":["
    "{\"id\":0,\"remain\":50,\"k\":0,\"tray_type\":\"PETG\",\"tray_color\":\"0000FF\","
    "\"tray_info_idx\":\"GFG99\",\"tray_sub_brands\":\"PETG HF\","
    "\"nozzle_temp_min\":230,\"nozzle_temp_max\":270,"
    "\"tag_uid\":\"mno\",\"tray_uuid\":\"pqr\",\"state\":0}"
    "],"
    "\"nozzles\":[{\"id\":0,\"diameter\":0.4,\"model\":\"H2D\"}],"
    "\"hms_errors\":[],"
    "\"stg\":[{\"idx\":1,\"name\":\"intro\"}],"
    "\"tray_change_log\":[{\"tray_id\":0}],"
    "\"ams_mapping\":[{\"ams_id\":0,\"tray_id\":0}],"
    "\"print_options\":{\"bed\":\"auto\"}"
    "}";

static void test_the_filter_fits(void)
{
    printf("the filter of the answer of BambuBuddy\n");

    DynamicJsonDocument filter(XTOUCH_DATASOURCE_FILTER_ROOM);

    check(!xtouch_datasource_fill_filter(filter), "the filter of the answer fits in its room");
    check(!filter.overflowed(), "the filter of the answer does not overflow");

    check(filter["state"].is<bool>(), "the filter holds the state of the printer");
    check(filter["temperatures"]["nozzle"].is<bool>(), "the filter holds the temperatures");
    check(filter["ams"].is<JsonArray>(), "the filter holds the units of the AMS");
    check(filter["vt_tray"].is<JsonArray>(), "the filter holds the spool outside the AMS");

    printf("  the filter of the answer takes %u bytes of its %d\n",
           (unsigned)filter.memoryUsage(), XTOUCH_DATASOURCE_FILTER_ROOM);
}

static void test_the_answer_through_the_filter(void)
{
    printf("the answer of BambuBuddy through the filter\n");

    DynamicJsonDocument filter(XTOUCH_DATASOURCE_FILTER_ROOM);
    check(!xtouch_datasource_fill_filter(filter), "the filter of the answer fits in its room");

    DynamicJsonDocument reader(4096);

    DeserializationError error = deserializeJson(reader, theAnswer,
                                                 DeserializationOption::Filter(filter));

    check(!error, "the answer of BambuBuddy is read through the filter");

    if (error)
    {
        printf("  the answer was not read: %s\n", error.c_str());
        return;
    }

    // The state of the printer.
    check(strcmp(reader["state"] | "", "RUNNING") == 0, "the state of the printer is there");
    check(strcmp(reader["name"] | "", "The printer of the user") == 0, "the name of the printer is there");
    check(reader["progress"].as<double>() > 42.0, "the progress of the print is there");
    check(reader["layer_num"].as<int>() == 120, "the layer of the print is there");
    check(reader["wifi_signal"].as<int>() == -58, "the signal of the network is there");
    check(reader["chamber_light"].as<bool>(), "the light of the chamber is there");
    check(reader["tray_now"].as<int>() == 2, "the slot that is printing is there");
    check(reader["hw_switch_state"].as<int>() == 1, "the switch of the printer is there");
    check(strcmp(reader["printer_serial"] | "", "01P00A380200138") == 0, "the number of the printer is there");

    // The temperatures.
    check(reader["temperatures"]["nozzle"].as<int>() == 220, "the temperature of the nozzle is there");
    check(reader["temperatures"]["bed"].as<int>() == 60, "the temperature of the bed is there");
    check(reader["temperatures"]["chamber"].as<int>() == 35, "the temperature of the chamber is there");

    // The units of the AMS and their slots.
    check(reader["ams"].is<JsonArray>(), "the units of the AMS are an array");
    check(reader["ams"].size() == 1, "the unit of the AMS is there");

    JsonObject unit = reader["ams"][0];

    check(unit["id"].as<int>() == 0, "the number of the unit is there");
    check(unit["humidity"].as<int>() == 4, "the dampness of the unit is there");
    check(unit["temp"].as<int>() == 28, "the warmth of the unit is there");
    check(unit["tray"].is<JsonArray>(), "the slots of the unit are an array");
    check(unit["tray"].size() == 2, "the two slots of the unit are there");

    JsonObject slot = unit["tray"][0];

    check(slot["id"].as<int>() == 0, "the number of the slot is there");
    check(slot["remain"].as<int>() == 100, "the filament that is left in the slot is there");
    check(strcmp(slot["tray_type"] | "", "PLA") == 0, "the kind of the filament is there");
    check(strcmp(slot["tray_color"] | "", "FF0000") == 0, "the colour of the filament is there");
    check(strcmp(slot["tray_info_idx"] | "", "GFL99") == 0, "the name of the filament is there");
    check(strcmp(slot["tray_sub_brands"] | "", "PLA Basic") == 0,
          "the brand/profile of the filament is there");
    check(slot["nozzle_temp_min"].as<int>() == 190, "the lowest warmth of the filament is there");
    check(slot["nozzle_temp_max"].as<int>() == 240, "the highest warmth of the filament is there");
    check(slot["exists"].as<bool>(), "the answer of the instance on the spool is there");
    check(!reader["ams"][0]["tray"][1]["exists"].as<bool>(), "the empty slot of the instance is there");

    // The spool outside the AMS.
    check(reader["vt_tray"].is<JsonArray>(), "the spool outside the AMS is an array");
    check(reader["vt_tray"].size() == 1, "the slot of the spool outside the AMS is there");
    check(strcmp(reader["vt_tray"][0]["tray_type"] | "", "PETG") == 0, "the kind of the spool is there");
    check(strcmp(reader["vt_tray"][0]["tray_color"] | "", "0000FF") == 0, "the colour of the spool is there");
    check(strcmp(reader["vt_tray"][0]["tray_sub_brands"] | "", "PETG HF") == 0,
          "the brand/profile of the spool is there");

    // The fields the device does not read are gone: the room of the reader
    // is what the filter is for.
    check(!reader.containsKey("nozzles"), "the nozzles are not in the reader");
    check(!reader.containsKey("hms_errors"), "the errors of the printer are not in the reader");
    check(!reader.containsKey("stg"), "the stages of the print are not in the reader");
    check(!reader.containsKey("tray_change_log"), "the log of the slots is not in the reader");
    check(!reader.containsKey("ams_mapping"), "the map of the AMS is not in the reader");
    check(!reader.containsKey("print_options"), "the options of the print are not in the reader");
    check(!reader["temperatures"].containsKey("nozzle_history"), "the history of the nozzle is not in the reader");
    check(!unit.containsKey("serial_number"), "the number of the unit is not in the reader");
    check(!unit.containsKey("dryer_slots"), "the slots of the dryer are not in the reader");
    check(!slot.containsKey("tag_uid"), "the tag of the filament is not in the reader");
    check(!slot.containsKey("tray_uuid"), "the number of the spool is not in the reader");

    printf("  the reader takes %u bytes of its 4096 for an answer of %u bytes\n",
           (unsigned)reader.memoryUsage(), (unsigned)strlen(theAnswer));
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    test_the_filter_fits();
    test_the_answer_through_the_filter();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
