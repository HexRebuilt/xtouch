#ifndef _XLCD_OBJECTS_COMMAND
#define _XLCD_OBJECTS_COMMAND

// The command that skips the objects of the plate.
//
// It is built here, away from the MQTT layer, so the command can be checked
// on the host (test/native/objects_test.cpp). A command with the wrong ids
// skips the wrong objects on a printer that is printing, and there is no way
// to take that back.

#include <ArduinoJson.h>
#include <string.h>

// Builds the "skip_objects" command.
//
// The ids are the ones of the objects of the plate: the "identify_id" of the
// sliced file, which is the id the printer knows the objects by.
//
// The printer does not take the skip back: what is skipped stays skipped,
// and the change is made when the layer that is being printed is done.
//
// Returns the length of the message, or 0 when it did not fit.
static inline int xtouch_objects_build_skip(char *buffer, size_t size,
                                             const char *sequenceId,
                                             const int *ids, int count)
{
    if (buffer == NULL || size == 0 || ids == NULL || count <= 0)
    {
        return 0;
    }

    // The room of the message. Every id takes a place of its own in the
    // list, and there are at most sixty-four of them. The room grows with
    // the list, so a plate with two objects does not take the room of a
    // plate with sixty-four of them.
    DynamicJsonDocument json(256 + count * 40);

    json["print"]["command"] = "skip_objects";
    json["print"]["sequence_id"] = sequenceId != NULL ? sequenceId : "";

    JsonArray list = json["print"].createNestedArray("obj_list");

    for (int i = 0; i < count; i++)
    {
        list.add(ids[i]);
    }

    if (json.overflowed())
    {
        // A list that does not fit is a list with objects missing from it,
        // and the printer would skip half of the plate.
        return 0;
    }

    size_t written = serializeJson(json, buffer, size);

    // The writer says how long the message is, not how much of it it wrote.
    // A message that is longer than the place it goes into is a message that
    // is cut in half, and half a command is not a command.
    return (written == 0 || written >= size) ? 0 : (int)written;
}

#endif
