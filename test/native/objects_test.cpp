// Native test for the objects of the plate.
//
// Two things are checked here, and both of them can only be checked on the
// host: the command that skips the objects, and the reading of the answer of
// Bambuddy about the objects that are on the plate.
//
// A command with the wrong ids skips the wrong objects on a printer that is
// printing, and a list that is read wrong is a list of objects that are not
// on the plate. Neither of them can be undone.
//
// Build and run:
//   ./test/native/run.sh

#include <stdio.h>
#include <string.h>

#include <ArduinoJson.h>

#include "xtouch/objects.h"
#include "xtouch/objects_command.hpp"
#include "xtouch/objects_parse.hpp"
#include "xtouch/mqtt_filter.hpp"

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
// The command that skips the objects

static void test_the_skip_command(void)
{
    printf("the command that skips the objects\n");

    char buffer[512];
    int ids[3] = {504, 12, 7};

    int written = xtouch_objects_build_skip(buffer, sizeof(buffer), "42", ids, 3);

    check(written > 0, "the command of the skip is written");
    check(strstr(buffer, "\"command\":\"skip_objects\"") != NULL,
          "the command is the one the printer knows");
    check(strstr(buffer, "\"sequence_id\":\"42\"") != NULL,
          "the command carries the number of the sequence");
    check(strstr(buffer, "\"obj_list\":[504,12,7]") != NULL,
          "the command carries the ids of the objects");

    // The answer of the command is read again, so the shape of it is checked
    // and not only its text.
    DynamicJsonDocument doc(1024);
    check(deserializeJson(doc, buffer) == DeserializationError::Ok,
          "the command of the skip is a message the printer can read");

    checkString(doc["print"]["command"] | "", "skip_objects",
                "the printer is told to skip the objects");
    checkString(doc["print"]["sequence_id"] | "", "42",
                "the number of the sequence is the one that is asked for");

    JsonArray list = doc["print"]["obj_list"].as<JsonArray>();
    checkInt(list.size(), 3, "the command carries three objects");
    checkInt(list[0] | -1, 504, "the first object of the command");
    checkInt(list[1] | -1, 12, "the second object of the command");
    checkInt(list[2] | -1, 7, "the third object of the command");

    // A list with nothing in it is not a command: the printer does not know
    // what to do with it, and every other program that sends this command
    // refuses it.
    check(xtouch_objects_build_skip(buffer, sizeof(buffer), "43", ids, 0) == 0,
          "a command without objects is not written");
    check(xtouch_objects_build_skip(buffer, sizeof(buffer), "43", NULL, 3) == 0,
          "a command without a list of objects is not written");

    // A message that does not fit is not a message: it is cut short, and the
    // printer would read half a command.
    char small[8];
    check(xtouch_objects_build_skip(small, sizeof(small), "44", ids, 3) == 0,
          "a command that does not fit is not written");

    // A plate with sixty-four objects is the most the printer takes.
    int many[XTOUCH_OBJECTS_MAX];
    for (int i = 0; i < XTOUCH_OBJECTS_MAX; i++)
    {
        many[i] = 100 + i;
    }

    written = xtouch_objects_build_skip(buffer, sizeof(buffer), "45", many, XTOUCH_OBJECTS_MAX);

    check(written > 0, "the command of sixty-four objects is written");
    check(written < (int)sizeof(buffer), "the command of sixty-four objects fits in its place");

    DynamicJsonDocument manyDoc(4096);
    check(deserializeJson(manyDoc, buffer) == DeserializationError::Ok,
          "the command of sixty-four objects is a message the printer can read");
    checkInt(manyDoc["print"]["obj_list"].as<JsonArray>().size(), XTOUCH_OBJECTS_MAX,
             "the command of sixty-four objects carries sixty-four objects");
}

// ---------------------------------------------------------------------------
// The answer of Bambuddy about the objects of the plate

static void test_the_answer_of_bambuddy(void)
{
    printf("the answer of Bambuddy about the objects\n");

    const char *answer = R"JSON(
    {
      "objects": [
        {"id": 504, "name": "Cube.stl", "x": 100.5, "y": 200.25, "skipped": false},
        {"id": 505, "name": "Vase.3mf", "x": 40.0, "y": 30.0, "skipped": true}
      ],
      "total": 2,
      "skipped_count": 1,
      "is_printing": true,
      "bbox_all": [20.0, 10.0, 120.0, 220.0]
    }
    )JSON";

    DynamicJsonDocument doc(2048);
    check(deserializeJson(doc, answer) == DeserializationError::Ok,
          "the answer of Bambuddy is read");

    XTouchPrintObject objects[XTOUCH_OBJECTS_MAX];
    float frame[4] = {-1.0f, -1.0f, -1.0f, -1.0f};

    int count = xtouch_objects_parse_json(doc.as<JsonVariant>(), objects, XTOUCH_OBJECTS_MAX, frame);

    checkInt(count, 2, "the answer of Bambuddy holds two objects");

    checkInt(objects[0].id, 504, "the id of the first object");
    checkString(objects[0].name, "Cube.stl", "the name of the first object");
    check(objects[0].placed, "the first object is placed");
    check(objects[0].x > 100.4f && objects[0].x < 100.6f, "the place of the first object in x");
    check(objects[0].y > 200.1f && objects[0].y < 200.4f, "the place of the first object in y");
    check(!objects[0].skipped, "the first object is not skipped");

    checkInt(objects[1].id, 505, "the id of the second object");
    checkString(objects[1].name, "Vase.3mf", "the name of the second object");
    check(objects[1].skipped, "the second object is skipped");

    check(frame[0] > 19.9f && frame[0] < 20.1f, "the frame of the objects starts in x");
    check(frame[1] > 9.9f && frame[1] < 10.1f, "the frame of the objects starts in y");
    check(frame[2] > 119.9f && frame[2] < 120.1f, "the frame of the objects ends in x");
    check(frame[3] > 219.9f && frame[3] < 220.1f, "the frame of the objects ends in y");

    // The place of an object is not always known: the printer does not say
    // where the object is when the file of the print does not hold it.
    const char *withoutPlace = R"JSON(
    {"objects": [{"id": 9, "name": "Thing.stl"}], "total": 1}
    )JSON";

    DynamicJsonDocument plain(512);
    check(deserializeJson(plain, withoutPlace) == DeserializationError::Ok,
          "the answer without a place is read");

    count = xtouch_objects_parse_json(plain.as<JsonVariant>(), objects, XTOUCH_OBJECTS_MAX, NULL);

    checkInt(count, 1, "the answer without a place holds one object");
    check(!objects[0].placed, "the object without a place is not placed");
    checkString(objects[0].name, "Thing.stl", "the name of the object without a place");

    // An answer that is not an answer is not a list of objects.
    const char *broken = R"JSON({"total": 2})JSON";

    DynamicJsonDocument empty(512);
    check(deserializeJson(empty, broken) == DeserializationError::Ok,
          "the broken answer is read");
    checkInt(xtouch_objects_parse_json(empty.as<JsonVariant>(), objects, XTOUCH_OBJECTS_MAX, NULL), -1,
             "an answer without a list of objects is refused");

    checkInt(xtouch_objects_parse_json(JsonVariant(), objects, XTOUCH_OBJECTS_MAX, NULL), -1,
             "nothing at all is refused");

    // A plate with more objects than the printer can skip is a plate the
    // user cannot do anything with.
    DynamicJsonDocument many(16384);
    JsonArray list = many.createNestedArray("objects");

    for (int i = 0; i < 100; i++)
    {
        JsonObject entry = list.createNestedObject();
        entry["id"] = 1000 + i;
        entry["name"] = "Object.stl";
        entry["x"] = 10.0f;
        entry["y"] = 10.0f;
    }

    count = xtouch_objects_parse_json(many.as<JsonVariant>(), objects, XTOUCH_OBJECTS_MAX, NULL);

    checkInt(count, XTOUCH_OBJECTS_MAX, "a plate with a hundred objects is cut to the sixty-four the printer takes");
}

// ---------------------------------------------------------------------------
// The filter of the message of the printer

static void test_the_filter_of_the_message(void)
{
    printf("the filter of the message of the printer\n");

    // The filter has to hold every key the device reads. A filter that does
    // not fit keeps things it should not and drops things it should keep,
    // and the device would read a state that is not the state of the printer.
    DynamicJsonDocument filter(2048);

    check(!xtouch_mqtt_fill_filter(filter), "the filter of the message fits in its room");
    check(!filter.overflowed(), "the filter of the message does not overflow");

    check(filter["print"]["s_obj"].is<bool>(), "the filter holds the list of the skipped objects");
    check(filter["print"]["fun"].is<bool>(), "the filter holds the bits of what the printer can do");
    check(filter["print"]["command"].is<bool>(), "the filter holds the command of the message");
    check(filter["print"]["ams"].is<bool>(), "the filter holds the state of the AMS");
    check(filter["ams"]["*"].is<bool>(), "the filter holds the AMS at the root of the message");
    check(filter["camera"]["*"].is<bool>(), "the filter holds the camera");

    printf("  the filter of the message takes %u bytes of its 2048\n",
           (unsigned)filter.memoryUsage());
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);

    test_the_skip_command();
    test_the_answer_of_bambuddy();
    test_the_filter_of_the_message();

    printf("%d checks, %d failures\n", checks, failures);

    return failures == 0 ? 0 : 1;
}
