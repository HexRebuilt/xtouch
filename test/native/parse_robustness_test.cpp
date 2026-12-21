// The robustness of the reading of the printer.
//
// The device reads a report of thirteen thousand seven hundred bytes every
// second, and a report that is cut in half, or that carries a string where a
// number must be, or that carries more units than the room of the device holds,
// must not put the device down or put the state of the printer in pieces. This
// test feeds the real parser the shapes that a broken or a changing printer can
// send, and checks two things: that the reader turns the broken shapes away at
// the door, and that the parser survives the strange ones without losing its
// mind or writing past the room it has.
//
// The parser is the real one of the firmware (xtouch/ams_data.hpp), compiled
// for the host, the way the test of the AMS does it.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include <ArduinoJson.h>

#include "xtouch/types.h"
#include "xtouch/ams_data.hpp"
#include "xtouch/ams_command.hpp"

// The globals the parser writes to, the way the test of the AMS provides them.
XTouchBambuStatus bambuStatus;
XTouchAmsFilamentSetting xTouchAmsFilamentSetting;
XTouchAmsSlotTarget xTouchAmsSlotTarget;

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

// ---------------------------------------------------------------------------
// The reader turns the broken shapes away at the door. The firmware checks the
// answer of the reader before it reads a single field, so a report that is cut
// in half never reaches the parser at all.

static void testTheBrokenShapesAreTurnedAway()
{
    printf("the broken shapes are turned away\n");

    struct BrokenCase
    {
        const char *name;
        const char *payload;
    };

    const BrokenCase broken[] = {
        {"a report cut in the middle", "{\"print\": {\"ams\": {\"ams\": ["},
        {"a brace left open", "{\"print\": "},
        {"only an opening brace", "{"},
        {"a comma with nothing", "{\"print\": {,,}}"},
        {"garbage", "not a report at all {{{ [[["},
        {"a string that never ends", "{\"print\": \"abc"},
        {"a number with no end", "{\"print\": {\"bed_temper\": 12."},
    };

    for (size_t i = 0; i < sizeof(broken) / sizeof(broken[0]); i++)
    {
        DynamicJsonDocument doc(2048);
        DeserializationError error = deserializeJson(doc, broken[i].payload);

        char what[128];
        snprintf(what, sizeof(what), "%s is turned away", broken[i].name);
        check(error != DeserializationError::Ok, what);
    }
}

// ---------------------------------------------------------------------------
// The parser survives the strange shapes that are still whole JSON. The count
// of the units is the number that must never run away: it lives in a room of
// XTOUCH_AMS_MAX_UNITS, and a count past it is a write past the room.

static void resetTheStatus()
{
    memset(&bambuStatus, 0, sizeof(bambuStatus));
}

static void checkTheCountIsInItsRoom(const char *what)
{
    checks++;

    if (bambuStatus.ams_unit_count < 0 || bambuStatus.ams_unit_count > XTOUCH_AMS_MAX_UNITS)
    {
        failures++;
        printf("  FAIL  %s (the count %d is out of its room of %d)\n",
               what, bambuStatus.ams_unit_count, XTOUCH_AMS_MAX_UNITS);
    }
}

static void testTheStrangeShapesAreSurvived()
{
    printf("the strange shapes are survived\n");

    struct StrangeCase
    {
        const char *name;
        const char *payload;
    };

    const StrangeCase strange[] = {
        {"an empty report", "{}"},
        {"a print with no AMS", "{\"print\": {}}"},
        {"the AMS that is null", "{\"print\": {\"ams\": null}}"},
        {"the units that are empty", "{\"print\": {\"ams\": {\"ams\": []}}}"},
        {"the units that are a string", "{\"print\": {\"ams\": {\"ams\": \"nope\"}}}"},
        {"a tray that is a string", "{\"print\": {\"ams\": {\"ams\": [{\"id\": 0, \"tray\": \"nope\"}]}}}"},
        {"an id that is a word", "{\"print\": {\"ams\": {\"ams\": [{\"id\": \"zero\", \"tray\": []}]}}}"},
        {"a unit that is null", "{\"print\": {\"ams\": {\"ams\": [null]}}}"},
        {"the mask that is all ones", "{\"ams\": {\"tray_exist_bits\": \"ffffffff\", \"ams\": {\"ams\": []}}}"},
        {"the mask that is not a number", "{\"ams\": {\"tray_exist_bits\": \"many\", \"ams\": {\"ams\": []}}}"},
        {"a remainder that is negative", "{\"print\": {\"ams\": {\"ams\": [{\"id\": 0, \"tray\": [{\"remain\": -1}]}}]}}"},
        {"the external spool that is a string", "{\"print\": {\"vt_tray\": \"nope\"}}"},
        {"the report of Bambu with no mask", "{\"ams\": {\"ams\": [{\"id\": 0, \"tray\": [{\"tray_type\": \"PLA\"}]}]}}"},
    };

    for (size_t i = 0; i < sizeof(strange) / sizeof(strange[0]); i++)
    {
        resetTheStatus();

        DynamicJsonDocument doc(2048);

        if (deserializeJson(doc, strange[i].payload) == DeserializationError::Ok)
        {
            xtouch_ams_parse_status_payload(doc.as<JsonVariant>());
        }

        checkTheCountIsInItsRoom(strange[i].name);
    }
}

// ---------------------------------------------------------------------------
// The room of the units is four. A printer that names more units than the room
// holds must not write past the room: the count is kept inside, and the units
// past the fourth are dropped, not written over the wall.

static void testMoreUnitsThanTheRoomHolds()
{
    printf("more units than the room holds\n");

    // Six units, when the room holds four.
    const char *payload =
        "{\"print\": {\"ams\": {\"ams\": ["
        "{\"id\": 0, \"tray\": [{\"tray_type\": \"PLA\"}]},"
        "{\"id\": 1, \"tray\": [{\"tray_type\": \"PLA\"}]},"
        "{\"id\": 2, \"tray\": [{\"tray_type\": \"PLA\"}]},"
        "{\"id\": 3, \"tray\": [{\"tray_type\": \"PLA\"}]},"
        "{\"id\": 4, \"tray\": [{\"tray_type\": \"PLA\"}]},"
        "{\"id\": 5, \"tray\": [{\"tray_type\": \"PLA\"}]}"
        "]}}, \"ams\": {\"tray_exist_bits\": \"3f\"}}";

    resetTheStatus();

    DynamicJsonDocument doc(2048);
    check(deserializeJson(doc, payload) == DeserializationError::Ok, "the report of six units is read");

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    checkTheCountIsInItsRoom("the report of six units");
    checkInt(bambuStatus.ams_unit_count, XTOUCH_AMS_MAX_UNITS, "the count is kept at the room of four");
}

// ---------------------------------------------------------------------------
// The shape the device really reads: two units, the AMS of the user. The
// robustness of the reading must not cost the truth of it — the real report
// still parses to the real count.

static void testTheRealReportStillParses()
{
    printf("the real report still parses\n");

    const char *payload =
        "{\"print\": {\"ams\": {\"ams\": ["
        "{\"id\": 0, \"humidity\": 4, \"temp\": 25.0, \"tray\": ["
        "{\"id\": 0, \"tray_type\": \"PLA\", \"remain\": 80},"
        "{\"id\": 1, \"tray_type\": \"PETG\", \"remain\": 40}]}"
        "]}}, \"ams\": {\"tray_exist_bits\": \"3\"}}";

    resetTheStatus();

    DynamicJsonDocument doc(2048);
    check(deserializeJson(doc, payload) == DeserializationError::Ok, "the real report is read");

    xtouch_ams_parse_status_payload(doc.as<JsonVariant>());

    checkInt(bambuStatus.ams_unit_count, 1, "the real report has the units it names");
}

int main()
{
    printf("the robustness of the reading of the printer\n");

    testTheBrokenShapesAreTurnedAway();
    testTheStrangeShapesAreSurvived();
    testMoreUnitsThanTheRoomHolds();
    testTheRealReportStillParses();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}