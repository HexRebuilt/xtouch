// The map between the commands of the device and the addresses of the API of
// BambuBuddy.
//
// The commands of the device are written in the language of the printer: the
// MQTT of Bambu. The API of BambuBuddy has an address of its own for every
// command, and the map is what turns one into the other.
//
// The test is made on the machine of the developer: no printer, no network,
// no server that takes twenty seconds to answer.

#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

#include "../../src/xtouch/bambuddy_command.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool good, const char *what)
{
    checks++;

    if (!good)
    {
        failures++;
        printf("FAIL: %s\n", what);
    }
}

// The map of a command.
static bool mapped(const char *request, int printerId, XTouchBambuddyCommand *out)
{
    return xtouch_bambuddy_command_map(request, printerId, out);
}

int main()
{
    XTouchBambuddyCommand command;

    // --- the objects of the plate that are to be skipped --------------------
    check(mapped("{\"print\":{\"command\":\"skip_objects\",\"sequence_id\":\"3\",\"obj_list\":[504]}}",
                  1, &command),
          "the skip of the objects is known");
    check(strcmp(command.path, "/api/v1/printers/1/print/skip-objects") == 0,
          "the skip of the objects has the address of the API");
    check(command.hasBody, "the skip of the objects has a body");
    check(strcmp(command.body, "[504]") == 0, "the body of the skip is a list of numbers");

    check(mapped("{\"print\":{\"command\":\"skip_objects\",\"obj_list\":[504,505,506]}}",
                  2, &command),
          "the skip of many objects is known");
    check(strcmp(command.path, "/api/v1/printers/2/print/skip-objects") == 0,
          "the number of the printer is in the address");
    check(strcmp(command.body, "[504,505,506]") == 0, "the body of the skip holds every number");

    check(!mapped("{\"print\":{\"command\":\"skip_objects\",\"obj_list\":[]}}", 1, &command),
          "the skip of nothing is not a command");
    check(!mapped("{\"print\":{\"command\":\"skip_objects\"}}", 1, &command),
          "the skip without a list is not a command");
    check(!mapped("{\"print\":{\"command\":\"skip_objects\",\"obj_list\":[0]}}", 1, &command),
          "the number zero is not an object");

    // --- the print is stopped, held or let go -----------------------------
    check(mapped("{\"print\":{\"command\":\"pause\"}}", 1, &command), "the hold of the print is known");
    check(strcmp(command.path, "/api/v1/printers/1/print/pause") == 0, "the hold has its address");

    check(mapped("{\"print\":{\"command\":\"resume\"}}", 1, &command), "the going on of the print is known");
    check(strcmp(command.path, "/api/v1/printers/1/print/resume") == 0, "the going on has its address");

    check(mapped("{\"print\":{\"command\":\"stop\"}}", 1, &command), "the stop of the print is known");
    check(strcmp(command.path, "/api/v1/printers/1/print/stop") == 0, "the stop has its address");

    // --- the speed of the print --------------------------------------------
    check(mapped("{\"print\":{\"command\":\"print_speed\",\"param\":\"2\"}}", 1, &command),
          "the speed of the print is known");
    check(strcmp(command.path, "/api/v1/printers/1/print-speed?mode=2") == 0,
          "the speed of the print has its address");

    check(!mapped("{\"print\":{\"command\":\"print_speed\",\"param\":\"9\"}}", 1, &command),
          "a speed that the API does not know is not a command");
    check(!mapped("{\"print\":{\"command\":\"print_speed\"}}", 1, &command),
          "the speed without a number is not a command");

    // --- the light of the chamber ------------------------------------------
    check(mapped("{\"system\":{\"command\":\"ledctrl\",\"led_mode\":\"on\"}}", 1, &command),
          "the light of the chamber is known");
    check(strcmp(command.path, "/api/v1/printers/1/chamber-light?on=true") == 0,
          "the light of the chamber has its address");

    check(mapped("{\"system\":{\"command\":\"ledctrl\",\"led_mode\":\"off\"}}", 1, &command),
          "the going out of the light is known");
    check(strcmp(command.path, "/api/v1/printers/1/chamber-light?on=false") == 0,
          "the going out of the light has its address");

    // --- the filament of a slot --------------------------------------------
    check(mapped("{\"print\":{\"command\":\"ams_change_filament\",\"target\":2}}", 1, &command),
          "the loading of a slot is known");
    check(strcmp(command.path, "/api/v1/printers/1/ams/load?tray_id=2") == 0,
          "the loading of a slot has its address");

    check(mapped("{\"print\":{\"command\":\"unload_filament\",\"target\":2}}", 1, &command),
          "the unloading of a slot is known");
    check(strcmp(command.path, "/api/v1/printers/1/ams/unload?tray_id=2") == 0,
          "the unloading of a slot has its address");

    check(!mapped("{\"print\":{\"command\":\"ams_change_filament\",\"target\":99}}", 1, &command),
          "a slot that the API does not know is not a command");

    // --- the filament that is written in a slot ------------------------------
    check(mapped("{\"print\":{\"command\":\"ams_filament_setting\",\"ams_id\":0,"
                 "\"slot_id\":2,\"tray_id\":2,\"tray_info_idx\":\"GFL99\","
                 "\"tray_type\":\"PLA\",\"tray_color\":\"FF0000\","
                 "\"nozzle_temp_min\":190,\"nozzle_temp_max\":240}}",
                 1, &command),
          "the writing of a filament is known");
    check(strstr(command.path, "/api/v1/printers/1/slots/0/2/configure") != NULL,
          "the writing of a filament has its address");
    check(strstr(command.path, "tray_info_idx=GFL99") != NULL,
          "the name of the filament is in the address");
    check(strstr(command.path, "tray_type=PLA") != NULL,
          "the kind of the filament is in the address");
    check(strstr(command.path, "tray_color=FF0000FF") != NULL,
          "the colour of the filament is in the address, with its opacity");
    check(strstr(command.path, "nozzle_temp_min=190") != NULL,
          "the lowest warmth of the filament is in the address");
    check(strstr(command.path, "nozzle_temp_max=240") != NULL,
          "the highest warmth of the filament is in the address");
    check(!command.hasBody, "the writing of a filament has no body");

    // The name of the filament has a space in it, and a space in an address
    // is a space that the server refuses.
    check(mapped("{\"print\":{\"command\":\"ams_filament_setting\",\"ams_id\":1,"
                 "\"tray_id\":0,\"tray_info_idx\":\"GFL99\",\"tray_type\":\"PLA\","
                 "\"tray_id_name\":\"PLA Basic\",\"tray_color\":\"FFFFFFFF\","
                 "\"nozzle_temp_min\":190,\"nozzle_temp_max\":240}}",
                 1, &command),
          "the writing of a filament with a name is known");
    check(strstr(command.path, "tray_sub_brands=PLA%20Basic") != NULL,
          "the name of the filament is escaped in the address");

    // The spool that is outside the printer is not a slot of an AMS, and the
    // API has no place for it.
    check(!mapped("{\"print\":{\"command\":\"ams_filament_setting\",\"ams_id\":255,"
                  "\"slot_id\":0,\"tray_id\":254,\"tray_info_idx\":\"GFL99\","
                  "\"tray_type\":\"PLA\",\"tray_color\":\"FFFFFFFF\","
                  "\"nozzle_temp_min\":190,\"nozzle_temp_max\":240}}",
                  1, &command),
          "the writing of the filament of the spool outside the printer is not a command");

    // --- the values that go into an address ----------------------------------
    char value[XTOUCH_BAMBUDDY_COMMAND_VALUE];

    check(xtouch_bambuddy_command_escape(value, sizeof(value), "GFL99"),
          "a plain value is escaped");
    check(strcmp(value, "GFL99") == 0, "a plain value is left as it is");

    check(xtouch_bambuddy_command_escape(value, sizeof(value), "PLA Basic"),
          "a value with a space is escaped");
    check(strcmp(value, "PLA%20Basic") == 0, "the space of a value is written as its number");

    check(xtouch_bambuddy_command_escape(value, sizeof(value), "a/b?c&d"),
          "a value with signs is escaped");
    check(strcmp(value, "a%2Fb%3Fc%26d") == 0, "the signs of a value are written as their numbers");

    check(xtouch_bambuddy_command_color(value, sizeof(value), "FF0000"),
          "a colour of six characters is made");
    check(strcmp(value, "FF0000FF") == 0, "the colour of six characters gets its opacity");

    check(xtouch_bambuddy_command_color(value, sizeof(value), "FF0000AA"),
          "a colour of eight characters is made");
    check(strcmp(value, "FF0000AA") == 0, "the colour of eight characters is left as it is");

    check(!xtouch_bambuddy_command_color(value, sizeof(value), "FF00"),
          "a colour that is not a colour is not made");

    // --- what is not a command at all --------------------------------------
    check(!mapped("{\"print\":{\"command\":\"push_status\"}}", 1, &command),
          "the asking of the status is not a command");
    check(!mapped("not a json at all", 1, &command), "a text that is not a command is not a command");
    check(!mapped("{\"print\":{\"command\":\"pause\"}}", 0, &command),
          "a command without a printer is not a command");
    check(!mapped(NULL, 1, &command), "nothing is not a command");

    // --- the address of a command -------------------------------------------
    char path[XTOUCH_BAMBUDDY_COMMAND_PATH];

    check(xtouch_bambuddy_command_path(path, sizeof(path), 7, "/print/pause"),
          "the address of a command is made");
    check(strcmp(path, "/api/v1/printers/7/print/pause") == 0, "the address holds the printer");

    check(!xtouch_bambuddy_command_path(path, sizeof(path), 0, "/print/pause"),
          "the address of a command without a printer is not made");
    check(!xtouch_bambuddy_command_path(path, 4, 1, "/print/pause"),
          "an address that does not fit is not made");

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
