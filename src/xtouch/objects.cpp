// The objects of the plate of the running print.
//
// The printer does not tell the device which objects are on the plate: the
// list lives in the file of the sliced print, and that file is far too big
// for the device to read it. The list therefore comes from the place that
// keeps the file - Bambuddy - while the command that skips an object goes to
// the printer itself, over its own MQTT connection.
//
// The list of the objects lives in the heap, not in the memory of the
// program: the memory of the chip is nearly full, and a list of sixty-four
// objects does not fit in what is left of it.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdlib.h>
#include <string.h>

#include "debug.h"
#include "http.hpp"
#include "objects.h"
#include "objects_parse.hpp"
#include "printer_id.h"
#include "types.h"

// The objects of the plate.
static XTouchPrintObject *xtouchObjects = NULL;
static int xtouchObjectsCount = 0;

// The number of objects the plate really has.
//
// The list that is kept has room for sixty-four objects. A plate with more
// of them is a plate the printer cannot skip, and that has to be known even
// when the rest of the list does not fit.
static int xtouchObjectsTotal = 0;

// The objects the printer says are skipped.
//
// The printer replaces the list every time it sends one, so an object that
// is not in it any more is not skipped any more.
static int xtouchSkippedIds[XTOUCH_OBJECTS_MAX];
static int xtouchSkippedCount = 0;

// The objects the user has chosen.
static bool xtouchSelected[XTOUCH_OBJECTS_MAX];

// The plate of the printer, in millimetres.
static float xtouchBedWidth = 256.0f;
static float xtouchBedHeight = 256.0f;

// The call that is told what happened to the command of the skip.
static XTouchSkipResultCallback xtouchSkipResultCallback = NULL;

// The call that is told when the printer says something new.
static XTouchObjectsChangedCallback xtouchObjectsChangedCallback = NULL;

// The plate of the printer of the user.
//
// The plate of the X1, of the P1 and of the A1 is the same: 256 by 256
// millimetres. The plate of the A1 mini is 180 by 180. A printer that is
// not known has the plate of the X1, which is the one of most of them.
static void xtouch_objects_read_the_bed(void)
{
    const char *model = xTouchConfig.xTouchPrinterModel;

    xtouchBedWidth = 256.0f;
    xtouchBedHeight = 256.0f;

    if (strcmp(model, "N1") == 0)
    {
        // The A1 mini.
        xtouchBedWidth = 180.0f;
        xtouchBedHeight = 180.0f;
    }
}

// Gives the memory of the objects back.
extern "C" void xtouch_objects_free(void)
{
    if (xtouchObjects != NULL)
    {
        free(xtouchObjects);
        xtouchObjects = NULL;
    }

    xtouchObjectsCount = 0;
    xtouchObjectsTotal = 0;
    xtouch_objects_clear_selection();
}

// Asks Bambuddy for the objects of the running print.
extern "C" int xtouch_objects_fetch(bool reload)
{
    if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
    {
        ConsoleInfo.println(F("[XTouch][Objects] No remote source configured"));
        return -1;
    }

    int printerId = 0;
    if (!xtouch_printer_id(&printerId))
    {
        ConsoleError.println(F("[XTouch][Objects] The printer of Bambuddy is not known"));
        return -1;
    }

    String url = String(xTouchConfig.xTouchBambuddyUrl);
    while (url.endsWith("/"))
    {
        url.remove(url.length() - 1);
    }
    url += "/api/v1/printers/";
    url += String(printerId);
    url += "/print/objects";

    if (reload)
    {
        // The reload asks Bambuddy to read the file of the printer again.
        // That takes a long time: the file is the whole of the sliced print.
        url += "?reload=true";
    }

    String body;
    int status = 0;

    // The question is asked from the task of the user interface, so the
    // screen waits for the answer. Four seconds are enough for a server on
    // the network of the user, and the user does not wait longer for a
    // picture of a plate.
    if (!xtouch_http_get(url.c_str(), xTouchConfig.xTouchBambuddyApiKey, body, status, 4000))
    {
        ConsoleError.printf("[XTouch][Objects] Bambuddy did not answer: %d\n", status);
        return -1;
    }

    DynamicJsonDocument doc(6144);
    if (deserializeJson(doc, body) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Objects] The answer of Bambuddy is not valid JSON"));
        return -1;
    }

    JsonVariant list = doc["objects"];

    if (!list.is<JsonArray>())
    {
        ConsoleError.println(F("[XTouch][Objects] The answer of Bambuddy holds no objects"));
        return -1;
    }

    int wanted = list.as<JsonArray>().size();

    // The number of the objects of the plate is remembered as it is, even
    // when the list does not fit: a plate with more objects than the
    // printer can skip cannot be skipped at all.
    xtouchObjectsTotal = wanted;

    if (wanted > XTOUCH_OBJECTS_MAX)
    {
        wanted = XTOUCH_OBJECTS_MAX;
    }

    if (wanted == 0)
    {
        // A plate with no objects: there is nothing to show and nothing to
        // skip.
        xtouch_objects_free();
        return 0;
    }

    // The memory of the objects is taken only when it is needed, and only
    // for as many objects as there are.
    XTouchPrintObject *room = (XTouchPrintObject *)realloc(xtouchObjects, sizeof(XTouchPrintObject) * wanted);

    if (room == NULL)
    {
        ConsoleError.println(F("[XTouch][Objects] There is no room for the objects of the plate"));
        return -1;
    }

    xtouchObjects = room;

    float frame[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    int count = xtouch_objects_parse_json(doc.as<JsonVariant>(), xtouchObjects, wanted, frame);

    if (count < 0)
    {
        return -1;
    }

    xtouchObjectsCount = count;
    xtouch_objects_clear_selection();

    // The plate is the one of the printer of the user. When the objects do
    // not fit on it - a printer with a bigger plate - the plate grows, so
    // that no object is drawn outside of it.
    xtouch_objects_read_the_bed();

    if (frame[2] > xtouchBedWidth)
    {
        xtouchBedWidth = frame[2];
    }

    if (frame[3] > xtouchBedHeight)
    {
        xtouchBedHeight = frame[3];
    }

    ConsoleInfo.printf("[XTouch][Objects] %d objects on the plate\n", count);
    return count;
}

extern "C" int xtouch_objects_count(void)
{
    return xtouchObjectsCount;
}

extern "C" const XTouchPrintObject *xtouch_objects_get(int index)
{
    if (index < 0 || index >= xtouchObjectsCount || xtouchObjects == NULL)
    {
        return NULL;
    }

    return &xtouchObjects[index];
}

extern "C" bool xtouch_objects_skipped(int id)
{
    for (int i = 0; i < xtouchSkippedCount; i++)
    {
        if (xtouchSkippedIds[i] == id)
        {
            return true;
        }
    }

    return false;
}

extern "C" void xtouch_objects_bed(float *width, float *height)
{
    if (width != NULL)
    {
        *width = xtouchBedWidth;
    }

    if (height != NULL)
    {
        *height = xtouchBedHeight;
    }
}

extern "C" bool xtouch_objects_printing(void)
{
    return bambuStatus.print_status == XTOUCH_PRINT_STATUS_RUNNING ||
           bambuStatus.print_status == XTOUCH_PRINT_STATUS_PAUSED ||
           bambuStatus.print_status == XTOUCH_PRINT_STATUS_PREPARE;
}

extern "C" bool xtouch_objects_can_skip(void)
{
    int count = xtouch_objects_count();

    if (count <= 0)
    {
        return false;
    }

    // One object on the plate: skipping it ends the print, and the user
    // asked to skip an object, not to stop the print.
    if (count == 1)
    {
        return false;
    }

    // More objects than the printer can skip.
    if (xtouchObjectsTotal > XTOUCH_OBJECTS_MAX)
    {
        return false;
    }

    // The bit forty-nine of what the printer says it can do says that the
    // printer can skip objects. A printer that says nothing about what it
    // can do is not held back because of it: many printers say nothing at
    // all about many things.
    if (bambuStatus.print_fun_known)
    {
        return (bambuStatus.print_fun & (1ULL << 49)) != 0;
    }

    return true;
}

extern "C" void xtouch_objects_report_skipped(const int *ids, int count)
{
    // The printer sends its status over and over again, and every message
    // carries the list of the objects that are skipped. The list is only
    // interesting when it is a different one, so the old list is compared
    // with the new one before anything is drawn again.
    int fresh[XTOUCH_OBJECTS_MAX];
    int freshCount = 0;

    if (ids != NULL && count > 0)
    {
        for (int i = 0; i < count && freshCount < XTOUCH_OBJECTS_MAX; i++)
        {
            fresh[freshCount++] = ids[i];
        }
    }

    if (freshCount != xtouchSkippedCount)
    {
        memcpy(xtouchSkippedIds, fresh, sizeof(int) * freshCount);
        xtouchSkippedCount = freshCount;
    }
    else
    {
        bool same = true;

        for (int i = 0; i < freshCount; i++)
        {
            if (xtouchSkippedIds[i] != fresh[i])
            {
                same = false;
                break;
            }
        }

        if (same)
        {
            return;
        }

        memcpy(xtouchSkippedIds, fresh, sizeof(int) * freshCount);
    }

    if (xtouchObjectsChangedCallback != NULL)
    {
        xtouchObjectsChangedCallback();
    }
}

extern "C" void xtouch_objects_select(int index, bool on)
{
    if (index < 0 || index >= XTOUCH_OBJECTS_MAX)
    {
        return;
    }

    xtouchSelected[index] = on;
}

extern "C" void xtouch_objects_clear_selection(void)
{
    memset(xtouchSelected, 0, sizeof(xtouchSelected));
}

extern "C" bool xtouch_objects_selected(int index)
{
    if (index < 0 || index >= XTOUCH_OBJECTS_MAX)
    {
        return false;
    }

    return xtouchSelected[index];
}

extern "C" int xtouch_objects_selection(int *out, int room)
{
    if (out == NULL || room <= 0)
    {
        return 0;
    }

    int count = 0;

    for (int i = 0; i < xtouchObjectsCount && count < room; i++)
    {
        if (!xtouchSelected[i])
        {
            continue;
        }

        out[count++] = xtouchObjects[i].id;
    }

    return count;
}

extern "C" void xtouch_objects_on_skip_result(XTouchSkipResultCallback callback)
{
    xtouchSkipResultCallback = callback;
}

extern "C" void xtouch_objects_report_skip_result(bool wentOut)
{
    if (xtouchSkipResultCallback == NULL)
    {
        return;
    }

    xtouchSkipResultCallback(wentOut);
}

extern "C" void xtouch_objects_on_changed(XTouchObjectsChangedCallback callback)
{
    xtouchObjectsChangedCallback = callback;
}
