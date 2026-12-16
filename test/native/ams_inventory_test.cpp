// Native test for the rules of the AMS inventory.
//
// The REST answer of BambuBuddy has more details about a slot than its MQTT
// answer can deliver. The rules that choose between them live in a plain
// header, so they can be checked here without a device.
//
// Build and run:
//   g++ -std=c++14 -O1 -Wall -I../../src ams_inventory_test.cpp -o ams_inventory_test

#include <stdio.h>
#include <string.h>

#include "xtouch/ams_inventory.hpp"

static int checks = 0;
static int failures = 0;

static void check(bool condition, const char *what)
{
    checks++;

    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
    }
}

static void checkString(const char *actual, const char *expected, const char *what)
{
    checks++;

    if (actual == NULL || strcmp(actual, expected) != 0)
    {
        failures++;
        printf("  FAIL  %s (expected \"%s\", got \"%s\")\n",
               what, expected, actual == NULL ? "(null)" : actual);
    }
}

static void checkInt(int actual, int expected, const char *what)
{
    checks++;

    if (actual != expected)
    {
        failures++;
        printf("  FAIL  %s (expected %d, got %d)\n", what, expected, actual);
    }
}

static XTouchAmsTray restTray(void)
{
    XTouchAmsTray tray;
    memset(&tray, 0, sizeof(tray));

    strcpy(tray.tray_type, "PLA");
    strcpy(tray.tray_color, "919191FF");
    strcpy(tray.tray_info_idx, "GFL99");
    strcpy(tray.tray_sub_brands, "Bambu PLA Basic");
    tray.nozzle_temp_min = 190;
    tray.nozzle_temp_max = 240;
    tray.exist = true;
    tray.remain = 80;
    tray.known_fields = XTOUCH_AMS_FIELD_TYPE | XTOUCH_AMS_FIELD_COLOR |
                        XTOUCH_AMS_FIELD_INFO | XTOUCH_AMS_FIELD_BRAND |
                        XTOUCH_AMS_FIELD_TEMP_MIN | XTOUCH_AMS_FIELD_TEMP_MAX |
                        XTOUCH_AMS_FIELD_EXISTS | XTOUCH_AMS_FIELD_REMAIN;
    tray.inventory_kind = XTOUCH_AMS_INVENTORY_KIND_BAMBU;

    return tray;
}

static XTouchAmsTray mqttTray(void)
{
    XTouchAmsTray tray;
    memset(&tray, 0, sizeof(tray));

    strcpy(tray.tray_type, "PLA");
    strcpy(tray.tray_color, "FF0000FF");
    tray.remain = 80;
    tray.known_fields = XTOUCH_AMS_FIELD_TYPE | XTOUCH_AMS_FIELD_COLOR |
                        XTOUCH_AMS_FIELD_REMAIN;
    tray.inventory_kind = XTOUCH_AMS_INVENTORY_KIND_BAMBU;

    return tray;
}

static void completeTheMqttTray(XTouchAmsTray *tray)
{
    strcpy(tray->tray_info_idx, "GFL95");
    strcpy(tray->tray_sub_brands, "PLA High Speed");
    tray->nozzle_temp_min = 200;
    tray->nozzle_temp_max = 230;
    tray->exist = true;
    tray->known_fields |= XTOUCH_AMS_FIELD_INFO | XTOUCH_AMS_FIELD_BRAND |
                          XTOUCH_AMS_FIELD_TEMP_MIN | XTOUCH_AMS_FIELD_TEMP_MAX |
                          XTOUCH_AMS_FIELD_EXISTS;
}

static void test_the_profile_name(void)
{
    printf("the profile name\n");

    XTouchAmsTray tray = restTray();
    checkString(xtouch_ams_profile_name(&tray), "Bambu PLA Basic",
                "the brand/profile is the first name of the slot");

    tray.tray_sub_brands[0] = '\0';
    checkString(xtouch_ams_profile_name(&tray), "GFL99",
                "the filament id is the fallback name");

    tray.tray_info_idx[0] = '\0';
    check(xtouch_ams_profile_name(&tray) == NULL,
          "a slot without a profile has no made-up name");
}

static void test_complete_details(void)
{
    printf("the completeness of a slot\n");

    XTouchAmsTray older = restTray();
    check(xtouch_ams_tray_has_complete_details(&older),
          "a REST slot with every field is complete");

    XTouchAmsTray current = mqttTray();
    check(!xtouch_ams_tray_has_complete_details(&current),
          "an incomplete MQTT slot is not complete");
    check(xtouch_ams_older_details_are_preferred(&older, &current),
          "the older details are preferred over an incomplete MQTT slot");

    completeTheMqttTray(&current);
    check(xtouch_ams_tray_has_complete_details(&current),
          "an MQTT slot with every field is complete");
    check(!xtouch_ams_older_details_are_preferred(&older, &current),
          "the older details do not hide a complete MQTT answer");

    XTouchAmsTray printer = mqttTray();
    printer.inventory_kind = XTOUCH_AMS_INVENTORY_KIND_PRINTER;
    check(!xtouch_ams_older_details_are_preferred(&older, &printer),
          "BambuBuddy details do not leak into the printer's own status");
}

static void test_merging_rest_details(void)
{
    printf("the details kept from REST\n");

    XTouchAmsTray older = restTray();
    XTouchAmsTray current = mqttTray();

    check(xtouch_ams_merge_missing_details(&current, &older),
          "the missing fields are taken from REST");
    checkString(current.tray_type, "PLA", "the kind delivered by MQTT is kept");
    checkString(current.tray_color, "FF0000FF", "the colour delivered by MQTT is kept");
    checkString(current.tray_info_idx, "GFL99", "the filament id comes from REST");
    checkString(current.tray_sub_brands, "Bambu PLA Basic",
                "the brand/profile comes from REST");
    checkInt(current.nozzle_temp_min, 190, "the minimum temperature comes from REST");
    checkInt(current.nozzle_temp_max, 240, "the maximum temperature comes from REST");
    check(current.exist, "the occupancy comes from REST");
    checkInt(current.remain, 80, "the remaining filament delivered by MQTT is kept");

    XTouchAmsTray complete = mqttTray();
    completeTheMqttTray(&complete);

    check(!xtouch_ams_merge_missing_details(&complete, &older),
          "a complete MQTT slot is not changed by REST");
    checkString(complete.tray_info_idx, "GFL95",
                "the filament id delivered by MQTT is not changed");
    checkInt(complete.nozzle_temp_min, 200,
             "the temperature delivered by MQTT is not changed");

    XTouchAmsTray empty = mqttTray();
    empty.tray_type[0] = '\0';
    empty.exist = false;
    empty.known_fields |= XTOUCH_AMS_FIELD_EXISTS;

    check(xtouch_ams_merge_missing_details(&empty, &older),
          "the missing details of an empty MQTT slot come from REST");
    checkString(empty.tray_type, "",
                "an empty kind reported by MQTT is not changed by REST");
    check(!empty.exist, "an empty slot reported by MQTT is not made occupied by REST");

    XTouchAmsTray explicitZero = mqttTray();
    explicitZero.nozzle_temp_min = 0;
    explicitZero.known_fields |= XTOUCH_AMS_FIELD_TEMP_MIN;

    check(xtouch_ams_merge_missing_details(&explicitZero, &older),
          "the other missing details of the slot come from REST");
    checkInt(explicitZero.nozzle_temp_min, 0,
             "a zero temperature reported by MQTT is not changed by REST");

    XTouchAmsTray explicitProfile = mqttTray();
    explicitProfile.tray_sub_brands[0] = '\0';
    explicitProfile.known_fields |= XTOUCH_AMS_FIELD_BRAND;

    check(xtouch_ams_merge_missing_details(&explicitProfile, &older),
          "the other missing details of the slot come from REST");
    checkString(explicitProfile.tray_sub_brands, "",
                "an empty brand reported by MQTT is not changed by REST");
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    test_the_profile_name();
    test_complete_details();
    test_merging_rest_details();

    printf("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
