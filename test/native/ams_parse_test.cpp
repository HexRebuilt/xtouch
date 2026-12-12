// Native test for the AMS payload parser.
//
// The parser is the part of the firmware that is hardest to check on the
// device: a wrong bit in the presence mask puts the filament of one slot on
// another. It is therefore compiled for the host and fed with the payloads
// the printer and Bambuddy really send.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include <ArduinoJson.h>

#include "xtouch/types.h"
#include "xtouch/ams_data.hpp"
#include "xtouch/ams_command.hpp"

// The globals the parser writes to.
XTouchBambuStatus bambuStatus;
XTouchAmsFilamentSetting xTouchAmsFilamentSetting;
XTouchAmsSlotTarget xTouchAmsSlotTarget;

// The tray that feeds the print is parsed on the C side, which is not part of
// this test. The behaviour it has to show is reproduced here so the rest of
// the parser can be checked against it.
extern "C" void xtouch_ams_parse_tray_now(int tray_now)
{
    bambuStatus.m_tray_now = tray_now;

    if (tray_now >= 0 && tray_now < 16)
    {
        bambuStatus.m_ams_id = tray_now >> 2;
        bambuStatus.m_tray_id = tray_now & 0x3;
    }
    else
    {
        bambuStatus.m_ams_id = tray_now;
        bambuStatus.m_tray_id = 0;
    }
}

static int failures = 0;
static int checks = 0;

static void check(bool condition, const char *what)
{
    checks++;
    if (!condition)
    {
        failures++;
        printf("  FAIL  %s\n", what);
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

static void checkString(const char *actual, const char *expected, const char *what)
{
    checks++;
    if (actual == NULL || strcmp(actual, expected) != 0)
    {
        failures++;
        printf("  FAIL  %s (expected \"%s\", got \"%s\")\n", what, expected, actual == NULL ? "(null)" : actual);
    }
}

// ---------------------------------------------------------------------------
// The bit layout of the presence mask

static void test_flag_bits(void)
{
    printf("tray flag bits\n");

    checkInt(xtouch_ams_tray_flag_bit(0, 0), 0, "AMS 0 slot 0");
    checkInt(xtouch_ams_tray_flag_bit(0, 3), 3, "AMS 0 slot 3");
    checkInt(xtouch_ams_tray_flag_bit(1, 0), 4, "AMS 1 slot 0");
    checkInt(xtouch_ams_tray_flag_bit(3, 3), 15, "AMS 3 slot 3");

    // An AMS-HT is a single-tray dry box: one consecutive bit per unit.
    checkInt(xtouch_ams_tray_flag_bit(128, 0), 16, "AMS-HT 128");
    checkInt(xtouch_ams_tray_flag_bit(129, 0), 17, "AMS-HT 129");

    // The A2L AMS Lite reports the physical unit 16 but its masks sit at the
    // position of unit 6, so they land on bits 24 to 27.
    checkInt(xtouch_ams_tray_flag_bit(16, 0), 24, "AMS Lite unit 16");
    checkInt(xtouch_ams_tray_flag_bit(6, 3), 27, "AMS Lite unit 6");

    // A rack AMS starts at global tray 28.
    checkInt(xtouch_ams_tray_flag_bit(32, 0), 28, "rack AMS");
    checkInt(xtouch_ams_tray_flag_bit(32, 3), 31, "rack AMS slot 3");

    // The external spool has no bit of its own.
    checkInt(xtouch_ams_tray_flag_bit(254, 0), -1, "external spool");
    checkInt(xtouch_ams_tray_flag_bit(255, 0), -1, "external spool 2");
}

// ---------------------------------------------------------------------------
// The hexadecimal masks

static void test_exist_bits(void)
{
    printf("presence masks\n");

    DynamicJsonDocument doc(512);
    doc["hex"] = "e";
    doc["dec"] = 14;
    doc["number"] = 3;
    doc["empty"] = "";
    doc["missing"] = nullptr;

    checkInt(xtouch_ams_exist_bits(doc["hex"]), 0x0e, "hex \"e\"");
    checkInt(xtouch_ams_exist_bits(doc["dec"]), 14, "a number");
    checkInt(xtouch_ams_exist_bits(doc["number"]), 3, "a small number");
    checkInt(xtouch_ams_exist_bits(doc["empty"]), -1, "an empty string");
    checkInt(xtouch_ams_exist_bits(doc["missing"]), -1, "a missing value");

    // The unit mask of an X1C with one AMS reads "2", which is the hex for
    // bit 1 - the unit id 1.
    DynamicJsonDocument units(512);
    units["ams_exist_bits"] = "2";
    checkInt(xtouch_ams_exist_bits(units["ams_exist_bits"]), 2, "unit mask \"2\"");
}

// ---------------------------------------------------------------------------
// The printer's own push_status

static void test_printer_payload(void)
{
    printf("printer push_status\n");

    const char *payload = R"JSON(
    {
      "print": {
        "ams": {
          "ams": [
            {
              "id": 0,
              "humidity": 4,
              "temp": 25.0,
              "tray": [
                {"id": 0, "tray_type": "PLA", "tray_color": "FF0000FF", "tray_info_idx": "GFL99", "remain": 80},
                {"id": 1, "tray_type": "PETG", "tray_color": "00FF00FF", "tray_info_idx": "GFG99", "remain": 40},
                {"id": 2, "tray_type": "", "tray_color": "", "tray_info_idx": "", "remain": 0},
                {"id": 3, "tray_type": "ABS", "tray_color": "FFFFFFFF", "tray_info_idx": "GFB99", "remain": 15}
              ]
            }
          ]
        },
        "vt_tray": {"id": 254, "tray_type": "TPU", "tray_color": "FF00FFFF", "tray_info_idx": "GFU99", "remain": 60}
      },
      "ams": {
        "ams_exist_bits": "2",
        "tray_exist_bits": "d",
        "tray_now": 5,
        "version": 3
      }
    })JSON";

    DynamicJsonDocument doc(2048);
    if (deserializeJson(doc, payload) != DeserializationError::Ok)
    {
        printf("  FAIL  the payload could not be read\n");
        failures++;
        return;
    }

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    checkInt(bambuStatus.ams_unit_count, 1, "one unit");

    XTouchAmsUnit *unit = &bambuStatus.ams_units[0];
    checkInt(unit->id, 0, "the unit id");
    checkInt(unit->humidity, 4, "the humidity");
    checkInt((int)unit->temp, 25, "the temperature");

    // The mask "d" is 1101 in binary, so slots 0, 2 and 3 hold a spool and
    // slot 1 is empty - even though the payload still names a material.
    check(unit->trays[0].exist, "slot 0 holds a spool");
    check(!unit->trays[1].exist, "slot 1 is empty");
    check(unit->trays[2].exist, "slot 2 holds a spool");
    check(unit->trays[3].exist, "slot 3 holds a spool");

    checkString(unit->trays[0].tray_type, "PLA", "the material of slot 0");
    checkString(unit->trays[0].tray_info_idx, "GFL99", "the filament id of slot 0");
    checkInt(unit->trays[0].remain, 80, "the remaining filament of slot 0");
    checkString(unit->trays[1].tray_type, "PETG", "the material of slot 1");
    checkInt(unit->trays[3].remain, 15, "the remaining filament of slot 3");

    // The external spool.
    checkInt(bambuStatus.vt_tray_count, 1, "one external spool");
    checkString(bambuStatus.vt_tray[0].tray_type, "TPU", "the material of the external spool");
    checkInt(bambuStatus.vt_tray[0].id, 254, "the id of the external spool");

    // The tray that feeds the print.
    xtouch_ams_parse_tray_now_json(doc["ams"]["tray_now"]);
    checkInt(bambuStatus.m_tray_now, 5, "the tray that feeds the print");
    checkInt(bambuStatus.m_ams_id, 1, "its unit");
    checkInt(bambuStatus.m_tray_id, 1, "its slot");
}

// ---------------------------------------------------------------------------
// A Bambuddy MQTT status

static void test_bambuddy_payload(void)
{
    printf("Bambuddy MQTT status\n");

    const char *payload = R"JSON(
    {
      "printer_id": 1,
      "printer_name": "X1C-1",
      "printer_serial": "00M09C411500579",
      "model": "X1C",
      "connected": true,
      "state": "RUNNING",
      "progress": 45.5,
      "temperatures": {"bed": 60.0, "bed_target": 60.0, "nozzle": 220.0, "nozzle_target": 220.0, "chamber": 35.0},
      "wifi_signal": -55,
      "chamber_light": true,
      "speed_level": 2,
      "cooling_fan_speed": 100,
      "tray_now": 2,
      "ams": [
        {
          "id": 0,
          "humidity": 4,
          "temp": 25.0,
          "tray": [
            {"id": 0, "tray_type": "PLA", "tray_color": "FF0000FF", "tray_sub_brands": "PLA Basic", "remain": 80},
            {"id": 1, "tray_type": "PETG", "tray_color": "00FF00FF", "tray_sub_brands": "PETG HF", "remain": 40}
          ]
        }
      ],
      "vt_tray": [
        {"id": 254, "tray_type": "TPU", "tray_color": "FF00FFFF", "remain": 60}
      ],
      "hms_errors": []
    })JSON";

    DynamicJsonDocument doc(2048);
    if (deserializeJson(doc, payload) != DeserializationError::Ok)
    {
        printf("  FAIL  the payload could not be read\n");
        failures++;
        return;
    }

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    checkInt(bambuStatus.ams_unit_count, 1, "one unit");
    checkInt(bambuStatus.ams_units[0].id, 0, "the unit id");
    checkString(bambuStatus.ams_units[0].trays[0].tray_type, "PLA", "the material of slot 0");
    checkString(bambuStatus.ams_units[0].trays[1].tray_type, "PETG", "the material of slot 1");

    // Without a mask the payload itself decides whether a slot holds a spool.
    check(bambuStatus.ams_units[0].trays[0].exist, "slot 0 holds a spool");
    check(bambuStatus.ams_units[0].trays[1].exist, "slot 1 holds a spool");
    check(!bambuStatus.ams_units[0].trays[2].exist, "slot 2 is empty");

    checkInt(bambuStatus.vt_tray_count, 1, "one external spool");
    checkString(bambuStatus.vt_tray[0].tray_type, "TPU", "the material of the external spool");

    xtouch_ams_parse_tray_now_json(doc["tray_now"]);
    checkInt(bambuStatus.m_tray_now, 2, "the tray that feeds the print");
    checkInt(bambuStatus.m_ams_id, 0, "its unit");
    checkInt(bambuStatus.m_tray_id, 2, "its slot");
}

// ---------------------------------------------------------------------------
// Two AMS units, the second one without a spool in every slot

static void test_two_units(void)
{
    printf("two AMS units\n");

    const char *payload = R"JSON(
    {
      "print": {
        "ams": {
          "ams": [
            {"id": 0, "tray": [{"id": 0, "tray_type": "PLA", "remain": 50}]},
            {"id": 1, "tray": [{"id": 0, "tray_type": "", "remain": 0}]}
          ]
        }
      },
      "ams": {"tray_exist_bits": "1"}
    })JSON";

    DynamicJsonDocument doc(2048);
    deserializeJson(doc, payload);

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    checkInt(bambuStatus.ams_unit_count, 2, "two units");
    checkInt(bambuStatus.ams_units[0].id, 0, "the id of the first unit");
    checkInt(bambuStatus.ams_units[1].id, 1, "the id of the second unit");

    // The mask "1" only covers the slot 0 of the first unit.
    check(bambuStatus.ams_units[0].trays[0].exist, "the first slot of the first unit holds a spool");
    check(!bambuStatus.ams_units[1].trays[0].exist, "the first slot of the second unit is empty");
}

// ---------------------------------------------------------------------------
// A payload that leaves out a slot keeps the right slot numbers

static void test_sparse_trays(void)
{
    printf("a payload with a gap\n");

    const char *payload = R"JSON(
    {
      "print": {
        "ams": {
          "ams": [
            {"id": 0, "tray": [{"id": 2, "tray_type": "ABS", "remain": 10}]}
          ]
        }
      },
      "ams": {"tray_exist_bits": "4"}
    })JSON";

    DynamicJsonDocument doc(1024);
    deserializeJson(doc, payload);

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    // The tray sits in slot 2, not in the first free slot.
    checkString(bambuStatus.ams_units[0].trays[2].tray_type, "ABS", "the material of slot 2");
    check(!bambuStatus.ams_units[0].trays[0].exist, "slot 0 is empty");
    check(bambuStatus.ams_units[0].trays[2].exist, "slot 2 holds a spool");
}

// ---------------------------------------------------------------------------
// The answer of the API of BambuBuddy
//
// The instance has no mask of the slots, but it says for every slot whether
// a spool is in it. That answer is the authority: a slot can carry the
// settings of a material without a spool being in it.

static void test_bambuddy_rest_payload(void)
{
    printf("Bambuddy REST status\n");

    const char *payload = R"JSON(
    {
      "id": 1,
      "name": "The printer of the user",
      "state": "RUNNING",
      "progress": 45.5,
      "temperatures": {"bed": 60.0, "bed_target": 60.0, "nozzle": 220.0, "nozzle_target": 220.0, "chamber": 35.0},
      "wifi_signal": -55,
      "chamber_light": true,
      "speed_level": 2,
      "cooling_fan_speed": 100,
      "tray_now": 2,
      "ams": [
        {
          "id": 0,
          "humidity": 4,
          "temp": 25.0,
          "tray": [
            {"id": 0, "tray_type": "PLA", "tray_color": "FF0000FF", "tray_info_idx": "GFL99", "remain": 80, "exists": true},
            {"id": 1, "tray_type": "PETG", "tray_color": "00FF00FF", "tray_info_idx": "GFG99", "remain": 40, "exists": true},
            {"id": 2, "tray_type": "", "tray_color": "", "tray_info_idx": "", "remain": 0, "exists": false},
            {"id": 3, "tray_type": "ABS", "tray_color": "FFFFFFFF", "tray_info_idx": "GFB99", "remain": 15, "exists": false}
          ]
        }
      ],
      "vt_tray": [
        {"id": 254, "tray_type": "TPU", "tray_color": "FF00FFFF", "remain": 60, "exists": true}
      ]
    })JSON";

    DynamicJsonDocument doc(4096);
    if (deserializeJson(doc, payload) != DeserializationError::Ok)
    {
        printf("  FAIL  the answer could not be read\n");
        failures++;
        return;
    }

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    checkInt(bambuStatus.ams_unit_count, 1, "one unit");
    checkInt(bambuStatus.ams_units[0].id, 0, "the id of the unit");
    checkString(bambuStatus.ams_units[0].trays[0].tray_type, "PLA", "the material of slot 0");
    checkString(bambuStatus.ams_units[0].trays[0].tray_info_idx, "GFL99", "the filament id of slot 0");
    checkInt(bambuStatus.ams_units[0].trays[0].remain, 80, "the filament that is left in slot 0");

    // The answer of the instance is the authority: slot 3 carries the
    // settings of a material, but no spool is in it.
    check(bambuStatus.ams_units[0].trays[0].exist, "slot 0 holds a spool");
    check(bambuStatus.ams_units[0].trays[1].exist, "slot 1 holds a spool");
    check(!bambuStatus.ams_units[0].trays[2].exist, "slot 2 is empty");
    check(!bambuStatus.ams_units[0].trays[3].exist, "slot 3 has no spool in it");

    checkInt(bambuStatus.vt_tray_count, 1, "one external spool");
    check(bambuStatus.vt_tray[0].exist, "the external spool holds a spool");
    checkString(bambuStatus.vt_tray[0].tray_type, "TPU", "the material of the external spool");
}

// ---------------------------------------------------------------------------
// The commands that write to the AMS

static void test_filament_setting_command(void)
{
    printf("the filament command\n");

    char buffer[512];
    int length = xtouch_ams_build_filament_setting(buffer, sizeof(buffer), "42",
                                                    1, 2, "GFL99", "PLA", "C8A26BFF",
                                                    "PLA Basic", "GFL99", 200, 230);
    check(length > 0, "the command fits");

    DynamicJsonDocument doc(1024);
    check(deserializeJson(doc, buffer) == DeserializationError::Ok, "the command is valid JSON");

    checkString(doc["print"]["command"], "ams_filament_setting", "the command name");
    checkString(doc["print"]["sequence_id"], "42", "the sequence id");

    // A physical AMS addresses the unit with ams_id and the slot with both
    // slot_id and tray_id.
    checkInt(doc["print"]["ams_id"], 1, "the unit");
    checkInt(doc["print"]["slot_id"], 2, "the slot");
    checkInt(doc["print"]["tray_id"], 2, "the tray");
    checkString(doc["print"]["tray_info_idx"], "GFL99", "the filament id");
    checkString(doc["print"]["tray_type"], "PLA", "the material");
    checkString(doc["print"]["tray_color"], "C8A26BFF", "the colour");
    checkString(doc["print"]["tray_id_name"], "PLA Basic", "the name");
    checkString(doc["print"]["setting_id"], "GFL99", "the setting id");
    checkInt(doc["print"]["nozzle_temp_min"], 200, "the lower temperature");
    checkInt(doc["print"]["nozzle_temp_max"], 230, "the upper temperature");

    // The external spool is a virtual unit: ams_id 255, slot 0 and tray 254.
    length = xtouch_ams_build_filament_setting(buffer, sizeof(buffer), "43",
                                               XTOUCH_AMS_EXTERNAL_MAIN_ID, 0, "GFU99", "TPU", "FF00FFFF",
                                               "TPU", "GFU99", 200, 240);
    check(length > 0, "the command for the external spool fits");

    DynamicJsonDocument external(1024);
    deserializeJson(external, buffer);
    checkInt(external["print"]["ams_id"], 255, "the unit of the external spool");
    checkInt(external["print"]["slot_id"], 0, "the slot of the external spool");
    checkInt(external["print"]["tray_id"], 254, "the tray of the external spool");

    // The name and the setting id may be left out.
    length = xtouch_ams_build_filament_setting(buffer, sizeof(buffer), "44",
                                               0, 0, "", "PLA", NULL, NULL, NULL, 200, 220);
    check(length > 0, "the plain command fits");

    DynamicJsonDocument plain(1024);
    deserializeJson(plain, buffer);
    check(!plain["print"].containsKey("tray_id_name"), "no name is sent when there is none");
    check(!plain["print"].containsKey("setting_id"), "no setting id is sent when there is none");
    checkString(plain["print"]["tray_color"], "FFFFFFFF", "the colour falls back to white");
}

static void test_load_slot_command(void)
{
    printf("the load command\n");

    memset(&bambuStatus, 0, sizeof(bambuStatus));

    char buffer[320];
    int length = xtouch_ams_build_load_slot(buffer, sizeof(buffer), "7", 1, 3);
    check(length > 0, "the command fits");

    DynamicJsonDocument doc(1024);
    check(deserializeJson(doc, buffer) == DeserializationError::Ok, "the command is valid JSON");

    checkString(doc["print"]["command"], "ams_change_filament", "the command name");
    checkInt(doc["print"]["ams_id"], 1, "the unit");
    checkInt(doc["print"]["slot_id"], 3, "the slot");

    // The target is the flat tray number.
    checkInt(doc["print"]["target"], 7, "the target");
    checkInt(doc["print"]["curr_temp"], 0, "the current temperature");

    // Without a known temperature range the printer heats to 210.
    checkInt(doc["print"]["tar_temp"], 210, "the target temperature");

    // With a known range it heats to the middle of it.
    bambuStatus.ams_unit_count = 1;
    bambuStatus.ams_units[0].id = 1;
    bambuStatus.ams_units[0].trays[3].nozzle_temp_min = 200;
    bambuStatus.ams_units[0].trays[3].nozzle_temp_max = 240;

    length = xtouch_ams_build_load_slot(buffer, sizeof(buffer), "8", 1, 3);
    deserializeJson(doc, buffer);
    checkInt(doc["print"]["tar_temp"], 220, "the target temperature of the range");

    // The external spool keeps the reserved target.
    length = xtouch_ams_build_load_slot(buffer, sizeof(buffer), "9", XTOUCH_AMS_EXTERNAL_MAIN_ID, 0);
    deserializeJson(doc, buffer);
    checkInt(doc["print"]["ams_id"], 255, "the unit of the external spool");
    checkInt(doc["print"]["slot_id"], 255, "the slot of the external spool");
    checkInt(doc["print"]["target"], 255, "the target of the external spool");
}

int main(void)
{
    printf("XTouch AMS parser\n\n");

    test_flag_bits();
    test_exist_bits();
    test_printer_payload();
    test_bambuddy_payload();
    test_bambuddy_rest_payload();
    test_two_units();
    test_sparse_trays();
    test_filament_setting_command();
    test_load_slot_command();

    printf("\n%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
