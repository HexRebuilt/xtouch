#ifndef _XLCD_OBJECTS_PARSE_HPP
#define _XLCD_OBJECTS_PARSE_HPP

// The reading of the answer of Bambuddy about the objects of the plate.
//
// It is here, away from the network, so the reading can be checked on the
// host (test/native/objects_test.cpp). A list that is read wrong sends the
// wrong ids to the printer, and the printer skips the wrong objects.

#include <ArduinoJson.h>
#include <string.h>

#include "objects.h"

// Reads the answer of Bambuddy about the objects of the running print.
//
// The answer looks like this:
//
//   {"objects":[{"id":504,"name":"Cube.stl","x":100.5,"y":200.25,
//                "skipped":false}],
//    "total":1,"skipped_count":0,"is_printing":true,
//    "bbox_all":[80.0,180.0,120.0,220.0]}
//
// The x and the y are the middle of the object in millimetres. They are
// missing when the printer did not say where the object is, and the object
// is then placed nowhere.
//
// The frame of the objects of the plate is given back in the four numbers
// that are asked for, when they are asked for.
//
// Returns the number of objects that were read, or -1 when the answer does
// not hold a list of objects.
static inline int xtouch_objects_parse_json(JsonVariant root, XTouchPrintObject *out, int room, float *frame)
{
    if (root.isNull() || out == NULL || room <= 0)
    {
        return -1;
    }

    JsonVariant list = root["objects"];

    if (!list.is<JsonArray>())
    {
        return -1;
    }

    int count = 0;

    for (JsonObject entry : list.as<JsonArray>())
    {
        // A plate with more objects than the printer can skip is a plate the
        // user cannot do anything with, so the rest of the list is left out.
        if (count >= room || count >= XTOUCH_OBJECTS_MAX)
        {
            break;
        }

        XTouchPrintObject *object = &out[count];
        memset(object, 0, sizeof(*object));

        object->id = entry["id"] | -1;

        if (object->id < 0)
        {
            continue;
        }

        const char *name = entry["name"] | "";
        strncpy(object->name, name, sizeof(object->name) - 1);
        object->name[sizeof(object->name) - 1] = '\0';

        // The place of the object is the middle of it. It is missing when the
        // printer did not say where the object is.
        if (!entry["x"].isNull() && !entry["y"].isNull())
        {
            object->x = entry["x"].as<float>();
            object->y = entry["y"].as<float>();
            object->placed = true;
        }

        object->skipped = entry["skipped"] | false;

        count++;
    }

    // The frame of the objects of the plate.
    if (frame != NULL)
    {
        frame[0] = frame[1] = frame[2] = frame[3] = 0.0f;

        JsonVariant all = root["bbox_all"];

        if (all.is<JsonArray>())
        {
            JsonArray corners = all.as<JsonArray>();

            if (corners.size() >= 4)
            {
                frame[0] = corners[0].as<float>();
                frame[1] = corners[1].as<float>();
                frame[2] = corners[2].as<float>();
                frame[3] = corners[3].as<float>();
            }
        }
    }

    return count;
}

#endif
