// The objects of the plate of the print, for the harness.
//
// The device asks Bambuddy for the list of the objects that are on the plate
// of the running print. The harness has no network and no Bambuddy, so the
// test puts the objects on the plate itself.
//
// The functions here are the ones the device has, with the same names and the
// same meaning, so the panel of the objects runs in the harness exactly as it
// runs on the device.

#include "harness.h"
#include "ui/ui_msgs.h"
#include "xtouch/objects.h"

#include <stdio.h>
#include <string.h>

static XTouchPrintObject harnessObjects[XTOUCH_OBJECTS_MAX];
static int harnessObjectCount = 0;

static int harnessSkipped[XTOUCH_OBJECTS_MAX];
static int harnessSkippedCount = 0;

static bool harnessSelected[XTOUCH_OBJECTS_MAX];

// The call the panel gives to hear what happened to the command.
static void (*harnessSkipCallback)(bool) = NULL;

// The call the panel gives to hear what the printer says.
static void (*harnessChangedCallback)(void) = NULL;

// Whether the command goes out to the printer.
//
// The device has a real MQTT connection; the harness has none, so the test
// decides whether the command goes out or not.
static bool harnessSkipGoesOut = true;

static float harnessBedWidth = 256.0f;
static float harnessBedHeight = 256.0f;

// Whether Bambuddy answers when the device asks for the objects.
static bool harnessAnswers = true;

extern "C" {

// Puts objects on the plate of the harness.
//
// The ids are the ones the printer knows the objects by; the x and the y are
// the middle of the object in millimetres. A count of zero empties the
// plate.
void harness_objects_place(int count, const int *ids, const float *x, const float *y)
{
    harnessObjectCount = 0;

    for (int i = 0; i < count && i < XTOUCH_OBJECTS_MAX; i++)
    {
        XTouchPrintObject *object = &harnessObjects[harnessObjectCount];

        memset(object, 0, sizeof(*object));

        object->id = ids[i];
        object->placed = x != NULL && y != NULL;
        object->x = x != NULL ? x[i] : 0.0f;
        object->y = y != NULL ? y[i] : 0.0f;

        snprintf(object->name, sizeof(object->name), "object%d.stl", ids[i]);

        harnessObjectCount++;
    }
}

// The size of the plate of the harness.
void harness_objects_bed(float width, float height)
{
    harnessBedWidth = width;
    harnessBedHeight = height;
}

// Whether Bambuddy answers the question about the objects.
void harness_objects_answer(bool answers)
{
    harnessAnswers = answers;
}

// Whether the command of the skip goes out to the printer.
void harness_objects_skip_goes_out(bool goesOut)
{
    harnessSkipGoesOut = goesOut;
}

// The stand-in for the part of the device that sends the command.
//
// The device sends the command over its own MQTT connection; the harness has
// no MQTT, so the stand-in only says whether the command went out.
static void harness_on_skip(void *s, lv_msg_t *m)
{
    (void)s;
    (void)m;

    xtouch_objects_report_skip_result(harnessSkipGoesOut);
}

// Watches for the command of the skip.
//
// The harness has to watch for it, or the panel never hears what happened
// to the command.
void harness_objects_watch(void)
{
    lv_msg_subscribe(XTOUCH_COMMAND_SKIP_OBJECTS, harness_on_skip, NULL);
}

int xtouch_objects_count(void)
{
    return harnessObjectCount;
}

bool xtouch_objects_get(int index, XTouchPrintObject *out)
{
    if (out == NULL || index < 0 || index >= harnessObjectCount)
    {
        return false;
    }

    *out = harnessObjects[index];

    return true;
}

bool xtouch_objects_skipped(int id)
{
    for (int i = 0; i < harnessSkippedCount; i++)
    {
        if (harnessSkipped[i] == id)
        {
            return true;
        }
    }

    return false;
}

void xtouch_objects_bed(float *width, float *height)
{
    if (width != NULL)
    {
        *width = harnessBedWidth;
    }

    if (height != NULL)
    {
        *height = harnessBedHeight;
    }
}

bool xtouch_objects_printing(void)
{
    return bambuStatus.print_status == XTOUCH_PRINT_STATUS_RUNNING ||
           bambuStatus.print_status == XTOUCH_PRINT_STATUS_PAUSED ||
           bambuStatus.print_status == XTOUCH_PRINT_STATUS_PREPARE;
}

bool xtouch_objects_can_skip(void)
{
    if (harnessObjectCount <= 0 || harnessObjectCount == 1)
    {
        return false;
    }

    if (bambuStatus.print_fun_known)
    {
        return (bambuStatus.print_fun & (1ULL << 49)) != 0;
    }

    return true;
}

int xtouch_objects_fetch(bool reload)
{
    (void)reload;

    if (!harnessAnswers)
    {
        return -1;
    }

    return harnessObjectCount;
}

// The answer of the plate that came in the background.
//
// The harness has no task of its own: the question is asked and the answer
// is ready at once, so the panel finds it at the first tick. The harness
// keeps the shape of the device all the same: the answer is taken once, and
// the next call says that nothing has come until the next answer.
static int harnessFetchAnswer = XTOUCH_OBJECTS_FETCH_NONE;
static bool harnessFetching = false;

void xtouch_objects_fetch_async(bool reload)
{
    harnessFetching = true;
    harnessFetchAnswer = xtouch_objects_fetch(reload);
}

bool xtouch_objects_take_the_work(bool *reload)
{
    (void)reload;

    // The harness answers at once: there is never a question that waits.
    return false;
}

void xtouch_objects_read_the_plate(bool reload)
{
    harnessFetchAnswer = xtouch_objects_fetch(reload);
    harnessFetching = false;
}

int xtouch_objects_fetch_result(void)
{
    if (harnessFetchAnswer == XTOUCH_OBJECTS_FETCH_NONE)
    {
        return XTOUCH_OBJECTS_FETCH_NONE;
    }

    int answer = harnessFetchAnswer;
    harnessFetchAnswer = XTOUCH_OBJECTS_FETCH_NONE;
    harnessFetching = false;

    return answer;
}

bool xtouch_objects_fetching(void)
{
    return harnessFetching;
}

void xtouch_objects_free(void)
{
    harnessObjectCount = 0;
    memset(harnessSelected, 0, sizeof(harnessSelected));
}

void xtouch_objects_report_skipped(const int *ids, int count)
{
    // The printer sends its status over and over again. The list of the
    // objects that are skipped only matters when it is a different one.
    int fresh[XTOUCH_OBJECTS_MAX];
    int freshCount = 0;

    if (ids != NULL)
    {
        for (int i = 0; i < count && freshCount < XTOUCH_OBJECTS_MAX; i++)
        {
            fresh[freshCount++] = ids[i];
        }
    }

    if (freshCount == harnessSkippedCount)
    {
        bool same = true;

        for (int i = 0; i < freshCount; i++)
        {
            if (harnessSkipped[i] != fresh[i])
            {
                same = false;
                break;
            }
        }

        if (same)
        {
            return;
        }
    }

    memcpy(harnessSkipped, fresh, sizeof(int) * freshCount);
    harnessSkippedCount = freshCount;

    if (harnessChangedCallback != NULL)
    {
        harnessChangedCallback();
    }
}

void xtouch_objects_select(int index, bool on)
{
    if (index < 0 || index >= XTOUCH_OBJECTS_MAX)
    {
        return;
    }

    harnessSelected[index] = on;
}

void xtouch_objects_clear_selection(void)
{
    memset(harnessSelected, 0, sizeof(harnessSelected));
}

bool xtouch_objects_selected(int index)
{
    if (index < 0 || index >= XTOUCH_OBJECTS_MAX)
    {
        return false;
    }

    return harnessSelected[index];
}

int xtouch_objects_selection(int *out, int room)
{
    if (out == NULL || room <= 0)
    {
        return 0;
    }

    int count = 0;

    for (int i = 0; i < harnessObjectCount && count < room; i++)
    {
        if (harnessSelected[i])
        {
            out[count++] = harnessObjects[i].id;
        }
    }

    return count;
}

void xtouch_objects_on_skip_result(XTouchSkipResultCallback callback)
{
    harnessSkipCallback = callback;
}

void xtouch_objects_report_skip_result(bool wentOut)
{
    if (harnessSkipCallback == NULL)
    {
        return;
    }

    harnessSkipCallback(wentOut);
}

// The answer of a command that goes out late.
//
// The device leaves the answer here when the command goes out through the
// API of BambuBuddy, and the panel takes it when it is drawn again.
static bool harnessSkipResultLateReady = false;
static bool harnessSkipResultLate = false;

void xtouch_objects_set_skip_result_late(bool wentOut)
{
    harnessSkipResultLate = wentOut;
    harnessSkipResultLateReady = true;
}

bool xtouch_objects_take_skip_result_late(bool *wentOut)
{
    if (!harnessSkipResultLateReady)
    {
        return false;
    }

    harnessSkipResultLateReady = false;

    if (wentOut != NULL)
    {
        *wentOut = harnessSkipResultLate;
    }

    return true;
}

void xtouch_objects_on_changed(XTouchObjectsChangedCallback callback)
{
    harnessChangedCallback = callback;
}

} /*extern "C"*/
