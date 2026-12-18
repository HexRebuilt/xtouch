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
#include <new>
#include <stdlib.h>
#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_heap_caps.h>

#include "debug.h"
#include "bambuddy_paths.hpp"
#include "http.hpp"
#include "objects.h"
#include "objects_parse.hpp"
#include "printer_id.h"
#include "tls_room.hpp"
#include "types.h"

// The lock of the list of the objects.
//
// The list is written in the task that reads the plate of BambuBuddy and is
// read in the task that draws the screen. The two tasks are not the same, and
// the memory of the list is given back and taken again while the screen is
// being drawn: a pointer into the list would point at memory that is not
// there any more.
//
// The lock is a lock of the processor and not a lock of a task: it is very
// short, and it is taken for the copy of one object and for nothing else.
static portMUX_TYPE xtouchObjectsMux = portMUX_INITIALIZER_UNLOCKED;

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
//
// The list is taken away from the readers first, and the memory is given back
// after: a reader that is copying an object is never left with a pointer to
// memory that is gone.
extern "C" void xtouch_objects_free(void)
{
    XTouchPrintObject *room = NULL;

    portENTER_CRITICAL(&xtouchObjectsMux);

    room = xtouchObjects;
    xtouchObjects = NULL;
    xtouchObjectsCount = 0;
    xtouchObjectsTotal = 0;

    memset(xtouchSelected, 0, sizeof(xtouchSelected));

    portEXIT_CRITICAL(&xtouchObjectsMux);

    if (room != NULL)
    {
        free(room);
    }
}

#ifdef XTOUCH_DEBUG_OBJECTS
// Fills the plate with the objects of the test.
//
// The objects are three, and they are the three states that the panel has to
// tell apart: an object that the user has touched and that is to be skipped,
// an object that the printer says is skipped already, and an object that is
// not touched at all.
//
// The places are in millimetres from the front left corner of the plate, the
// way Bambuddy gives them.
static int xtouch_objects_fill_the_test_objects(XTouchPrintObject *room)
{
    memset(room, 0, sizeof(XTouchPrintObject) * 3);

    room[0].id = 1;
    room[0].placed = true;
    room[0].x = 70.0f;
    room[0].y = 70.0f;
    strncpy(room[0].name, "ONE", XTOUCH_OBJECT_NAME_MAX - 1);

    room[1].id = 2;
    room[1].placed = true;
    room[1].x = 150.0f;
    room[1].y = 105.0f;
    strncpy(room[1].name, "TWO", XTOUCH_OBJECT_NAME_MAX - 1);

    room[2].id = 3;
    room[2].placed = true;
    room[2].x = 190.0f;
    room[2].y = 185.0f;
    strncpy(room[2].name, "THREE", XTOUCH_OBJECT_NAME_MAX - 1);

    return 3;
}
#endif

// Asks Bambuddy for the objects of the running print.
extern "C" int xtouch_objects_fetch(bool reload)
{
    if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
    {
        ConsoleInfo.println(F("[XTouch][Objects] No remote source configured"));
        return -1;
    }

    // The room of the chip is wanted for the whole reading of the plate, and
    // the connection with the printer is on hold for the whole reading too.
    //
    // The reading asks the instance of BambuBuddy twice: once for the number
    // of the printer, and once for the list of the objects. The hold is
    // counted, so the second question does not give the printer back in the
    // middle of the reading: the connection of the printer then came and went
    // every thirty seconds, the page of the setup did not come at all, and
    // the chip ran out of memory while the two of them fought for it.
    if (!xtouch_client_lock_wait_for(XTOUCH_HTTP_LOCK_WAIT))
    {
        return -1;
    }

    xtouch_client_lock_hold_printer();

    int printerId = 0;
    if (!xtouch_printer_id(&printerId))
    {
        ConsoleError.println(F("[XTouch][Objects] The printer of Bambuddy is not known"));

        // The reading of the plate is over: the printer is given back, and the
        // room of the chip with it. The connection of the printer is made
        // again in the background.
        xtouch_client_lock_resume_printer();

        xtouch_client_lock_give();

        return -1;
    }

#ifdef XTOUCH_DEBUG_OBJECTS
    ConsoleInfo.printf("[TRACE] the objects: the printer is %d, the stack of the task has "
                       "%d bytes left\n",
                       printerId, (int)uxTaskGetStackHighWaterMark(NULL));
#endif

    // The address of the objects of the plate. The reload asks Bambuddy to
    // read the file of the printer again: that takes a long time, because
    // the file is the whole of the sliced print.
    char url[256];

    if (!xtouch_bambuddy_objects_path(url, sizeof(url), xTouchConfig.xTouchBambuddyUrl,
                                      printerId, reload))
    {
        ConsoleError.println(F("[XTouch][Objects] The address of BambuBuddy does not fit"));

        // The reading of the plate is over: the printer is given back, and the
        // room of the chip with it.
        xtouch_client_lock_resume_printer();

        xtouch_client_lock_give();

        return -1;
    }

    String &body = xtouch_internet_body();
    int status = 0;

    // The question is asked from the task that reads the plate, and not from
    // the task of the user interface: the screen does not wait for the
    // server. The instance of BambuBuddy that is on the internet asks its
    // own printer and waits for the answer, and the answer takes twenty
    // seconds and more.
    //
    // The lock of the connection is held while the answer is read: the body of
    // the answer is in a room that every question shares, and another question
    // must not write into it while this one is being read. The lock is
    // already held here - it was taken before the number of the printer was
    // asked for - and the lock of the chip is a lock that the same task may
    // take again.
    bool asked = xtouch_http_bambuddy_get(url, xTouchConfig.xTouchBambuddyApiKey, body, status);
    bool parsed = false;

#ifdef XTOUCH_DEBUG_OBJECTS
    ConsoleInfo.printf("[TRACE] the objects: the answer came with %d, the body has %u bytes, "
                       "the stack of the task has %d bytes left\n",
                       status, (unsigned)body.length(),
                       (int)uxTaskGetStackHighWaterMark(NULL));
#endif

    // The answer is read into a document of its own.
    //
    // The document is on the memory of the chip and not on the stack: the
    // stack of this task is the stack of the handshake of TLS, and a
    // document of six kilobytes on the stack leaves nothing for the
    // handshake. The device found it the hard way: the task of the plate
    // died with "Stack canary watchpoint triggered" in the middle of the
    // arithmetic of the big numbers of the library of TLS, and the panel of
    // the objects took the whole device down with it.
    //
    // The room of the document is the size of the answer and not more: the
    // memory of the chip is in pieces when the panel is opened, and the
    // biggest piece of it is a few kilobytes. A room of six kilobytes for
    // every answer takes the piece that the list of the objects needs.
    //
    // The room of the body of the answer is shared by every question, and the
    // question that comes next writes into it. The document keeps its own
    // copy of the answer, so the reading of the objects may go on after the
    // lock is given back.
    size_t roomSize = 256 + body.length() + (body.length() / 2);

    if (roomSize > 6144)
    {
        roomSize = 6144;
    }

    DynamicJsonDocument *doc = new (std::nothrow) DynamicJsonDocument(roomSize);

    if (doc == NULL)
    {
        ConsoleError.println(F("[XTouch][Objects] There is no room for the answer of Bambuddy"));

        // The reading of the plate is over: the printer is given back, and the
        // room of the chip with it.
        xtouch_client_lock_resume_printer();

        xtouch_client_lock_give();

        return -1;
    }

    if (asked)
    {
        DeserializationError error = deserializeJson(*doc, body);

        if (error == DeserializationError::NoMemory)
        {
            // The answer of Bambuddy is bigger than the room that was made
            // for it. The room is the size of the answer and a half, and the
            // answer is read in the room of the body of the device, which
            // holds a few kilobytes.
            ConsoleError.printf("[XTouch][Objects] The answer of Bambuddy does not fit in "
                                "the room of the device: %u bytes were wanted\n",
                                (unsigned)roomSize);
        }
        else if (error != DeserializationError::Ok)
        {
            ConsoleError.printf("[XTouch][Objects] The answer of Bambuddy is not valid JSON: %s\n",
                                error.c_str());
        }
        else
        {
            parsed = (*doc)["objects"].is<JsonArray>();
        }
    }
    else
    {
        ConsoleError.printf("[XTouch][Objects] Bambuddy did not answer: %d\n", status);
    }

    // The reading of the plate is over: the printer is given back, and the
    // room of the chip with it. The connection of the printer is made again
    // in the background.
    xtouch_client_lock_resume_printer();

    xtouch_client_lock_give();

    if (!asked)
    {
        delete doc;
        return -1;
    }

    if (!parsed)
    {
        ConsoleError.println(F("[XTouch][Objects] The answer of Bambuddy holds no objects"));
        delete doc;
        return -1;
    }

    int wanted = (*doc)["objects"].as<JsonArray>().size();

    // The number of the objects of the plate is remembered as it is, even
    // when the list does not fit: a plate with more objects than the
    // printer can skip cannot be skipped at all.
    xtouchObjectsTotal = wanted;

    if (wanted > XTOUCH_OBJECTS_MAX)
    {
        wanted = XTOUCH_OBJECTS_MAX;
    }

#ifdef XTOUCH_DEBUG_OBJECTS
    // The build of the test needs three objects on the plate, even when the
    // printer has none: the colours of the objects have to be seen on the
    // chip.
    if (wanted == 0)
    {
        wanted = 3;
    }
#endif

    if (wanted == 0)
    {
        // A plate with no objects: there is nothing to show and nothing to
        // skip.
        xtouch_objects_free();
        delete doc;
        return 0;
    }

    // The memory of the objects is taken only when it is needed, and only
    // for as many objects as there are.
    //
    // The old list is not given back here: it is given back after the new
    // one is in place, and the readers of the list are not left with a
    // pointer to memory that is gone.
    XTouchPrintObject *room = (XTouchPrintObject *)malloc(sizeof(XTouchPrintObject) * wanted);

    if (room == NULL)
    {
        ConsoleError.println(F("[XTouch][Objects] There is no room for the objects of the plate"));
        delete doc;
        return -1;
    }

    float frame[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    int count = xtouch_objects_parse_json(doc->as<JsonVariant>(), room, wanted, frame);

#ifdef XTOUCH_DEBUG_OBJECTS
    // The build of the test puts objects on the plate.
    //
    // The only printer that the device knows is a printer of the test that is
    // idle, and a printer that is idle has no objects on its plate: the panel
    // would show nothing at all, and the colours of the objects - the red of
    // the object that is to be skipped and the red of the object that is
    // skipped already - could not be seen on the chip.
    if (count == 0)
    {
        count = xtouch_objects_fill_the_test_objects(room);
    }
#endif

    delete doc;

    if (count < 0)
    {
        free(room);
        return -1;
    }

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

    // The new list takes the place of the old one, and the old one is given
    // back after: a reader that is copying an object is never left with a
    // pointer to memory that is gone.
    XTouchPrintObject *old = NULL;

    portENTER_CRITICAL(&xtouchObjectsMux);

    old = xtouchObjects;
    xtouchObjects = room;
    xtouchObjectsCount = count;

    memset(xtouchSelected, 0, sizeof(xtouchSelected));

    portEXIT_CRITICAL(&xtouchObjectsMux);

    if (old != NULL)
    {
        free(old);
    }

#ifdef XTOUCH_DEBUG_OBJECTS
    // The state of the objects of the test.
    //
    // The first object is the one that the user has touched: it is to be
    // skipped. The second one is the one that the printer says is skipped
    // already: the list of the skipped ids is the way the printer tells it,
    // and the panel reads that list.
    xtouch_objects_select(0, true);

    int skipped = 2;
    xtouch_objects_report_skipped(&skipped, 1);
#endif

    ConsoleInfo.printf("[XTouch][Objects] %d objects on the plate\n", count);
    return count;
}

// The state of the plate.
//
// The state is written in the task that draws the screen and it is read in
// the task of the portal, which is the task that reads the plate. The two
// tasks are not the same, and the state is protected by the lock of the
// objects.
//
// The state is three things, and they are three things in the memory of the
// program: the number of the objects of the plate, the place of them, and the
// answer of the last question. A fourth thing - the question that is wanted
// and not made yet - is a mark in the answer itself, so that the memory of
// the program does not grow.
//
// The memory of the program must not grow. The radio of the chip breaks the
// memory of the chip in a completely different way when the memory of the
// program moves by a few bytes, and the printer stopped answering when the
// task of the plate was in the memory of the program:
//
// [XTouch][TLS room] the printer: ... the chip has 54176 bytes free, 0 in one piece
//
// The shipped build says this instead:
//
// [XTouch][TLS room] the printer: ... the chip has 59320 bytes free, 14324 in one piece
//
// The fourteen kilobytes in one piece are the room that the question of the
// instance of BambuBuddy needs when the panel of the objects is opened.

// True while the plate is being read, or while the reading is wanted.
static volatile bool xtouchObjectsFetching = false;

// The answer of the plate that came in.
//
// The number is XTOUCH_OBJECTS_FETCH_NONE when no answer has come yet, and
// it is XTOUCH_OBJECTS_WANTED or XTOUCH_OBJECTS_WANTED_RELOAD when the
// question is wanted and not made yet.
static volatile int xtouchObjectsAnswer = XTOUCH_OBJECTS_FETCH_NONE;

// Asks BambuBuddy for the objects of the running print, in the background.
//
// The question takes seconds, and the screen of the device must go on being
// drawn while it waits.
//
// The question is not made here: the task of the screen cannot wait for the
// answer of the server, and the answer of the server is twenty seconds long
// at times. The question is left for the task of the portal, which reads the
// plate in the room that it has.
extern "C" void xtouch_objects_fetch_async(bool reload)
{
    portENTER_CRITICAL(&xtouchObjectsMux);

    if (xtouchObjectsFetching)
    {
        // The plate is being read already. A second question would make the
        // server slower without making the answer any sooner.
        portEXIT_CRITICAL(&xtouchObjectsMux);
        return;
    }

    xtouchObjectsAnswer = reload ? XTOUCH_OBJECTS_WANTED_RELOAD : XTOUCH_OBJECTS_WANTED;
    xtouchObjectsFetching = true;

    portEXIT_CRITICAL(&xtouchObjectsMux);

#ifdef XTOUCH_DEBUG_OBJECTS
    // How much of the memory of the chip is in one piece.
    //
    // The biggest piece of the memory is the number that says whether the
    // question of the instance can be made at all.
    ConsoleInfo.printf("[TRACE] the objects: the biggest piece of the chip is %u bytes\n",
                        (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DEFAULT));
#endif
}

// Takes the question that is wanted.
//
// The task of the portal asks this before it waits for a browser, and it does
// the question when the answer is yes. The question is taken once: the next
// call says that there is nothing to do until the next question.
//
// The answer says whether the question is wanted, and the reload says whether
// the file of the printer is to be read again.
extern "C" bool xtouch_objects_take_the_work(bool *reload)
{
    bool wanted = false;

    portENTER_CRITICAL(&xtouchObjectsMux);

    int answer = xtouchObjectsAnswer;

    if (answer == XTOUCH_OBJECTS_WANTED || answer == XTOUCH_OBJECTS_WANTED_RELOAD)
    {
        wanted = true;

        if (reload != NULL)
        {
            *reload = (answer == XTOUCH_OBJECTS_WANTED_RELOAD);
        }

        // The question is taken: the answer is empty until the question is
        // done.
        xtouchObjectsAnswer = XTOUCH_OBJECTS_FETCH_NONE;
    }

    portEXIT_CRITICAL(&xtouchObjectsMux);

    return wanted;
}

// Reads the plate and leaves the answer for the panel.
//
// The question is made by the task of the portal: the handshake of TLS to the
// instance of BambuBuddy needs a stack of twelve kilobytes, and the task of
// the portal has one. A task of its own cannot be made: the memory of the
// chip is in pieces once the radio is up, and the biggest piece of it is
// then smaller than the stack of the task.
//
// The task of the portal does the same handshake for the list of the
// filaments of the AMS, and it has been doing it since the portal exists.
extern "C" void xtouch_objects_read_the_plate(bool reload)
{
    int count = xtouch_objects_fetch(reload);

    portENTER_CRITICAL(&xtouchObjectsMux);

    xtouchObjectsAnswer = count;
    xtouchObjectsFetching = false;

    portEXIT_CRITICAL(&xtouchObjectsMux);
}

// The answer of the plate that came in.
//
// The answer is taken: the next call says that nothing has come until the
// next answer.
//
// The answer of a question that is wanted but not made yet is not an answer:
// the panel is told that the plate is being read.
extern "C" int xtouch_objects_fetch_result(void)
{
    int answer = xtouchObjectsAnswer;

    if (answer == XTOUCH_OBJECTS_FETCH_NONE || answer == XTOUCH_OBJECTS_WANTED ||
        answer == XTOUCH_OBJECTS_WANTED_RELOAD)
    {
        return XTOUCH_OBJECTS_FETCH_NONE;
    }

    xtouchObjectsAnswer = XTOUCH_OBJECTS_FETCH_NONE;

    return answer;
}

// True while the plate is being read.
extern "C" bool xtouch_objects_fetching(void)
{
    return xtouchObjectsFetching;
}

extern "C" int xtouch_objects_count(void)
{
    int count;

    portENTER_CRITICAL(&xtouchObjectsMux);

    count = xtouchObjectsCount;

    portEXIT_CRITICAL(&xtouchObjectsMux);

    return count;
}

extern "C" bool xtouch_objects_get(int index, XTouchPrintObject *out)
{
    if (out == NULL || index < 0)
    {
        return false;
    }

    bool found = false;

    portENTER_CRITICAL(&xtouchObjectsMux);

    if (index < xtouchObjectsCount && xtouchObjects != NULL)
    {
        *out = xtouchObjects[index];
        found = true;
    }

    portEXIT_CRITICAL(&xtouchObjectsMux);

    return found;
}

extern "C" bool xtouch_objects_skipped(int id)
{
    bool skipped = false;

    portENTER_CRITICAL(&xtouchObjectsMux);

    for (int i = 0; i < xtouchSkippedCount; i++)
    {
        if (xtouchSkippedIds[i] == id)
        {
            skipped = true;
            break;
        }
    }

    portEXIT_CRITICAL(&xtouchObjectsMux);

    return skipped;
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

    bool changed = false;

    portENTER_CRITICAL(&xtouchObjectsMux);

    if (freshCount != xtouchSkippedCount)
    {
        memcpy(xtouchSkippedIds, fresh, sizeof(int) * freshCount);
        xtouchSkippedCount = freshCount;
        changed = true;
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

        if (!same)
        {
            memcpy(xtouchSkippedIds, fresh, sizeof(int) * freshCount);
            changed = true;
        }
    }

    portEXIT_CRITICAL(&xtouchObjectsMux);

    if (!changed)
    {
        return;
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

    portENTER_CRITICAL(&xtouchObjectsMux);

    xtouchSelected[index] = on;

    portEXIT_CRITICAL(&xtouchObjectsMux);
}

extern "C" void xtouch_objects_clear_selection(void)
{
    portENTER_CRITICAL(&xtouchObjectsMux);

    memset(xtouchSelected, 0, sizeof(xtouchSelected));

    portEXIT_CRITICAL(&xtouchObjectsMux);
}

extern "C" bool xtouch_objects_selected(int index)
{
    if (index < 0 || index >= XTOUCH_OBJECTS_MAX)
    {
        return false;
    }

    bool selected;

    portENTER_CRITICAL(&xtouchObjectsMux);

    selected = xtouchSelected[index];

    portEXIT_CRITICAL(&xtouchObjectsMux);

    return selected;
}

extern "C" int xtouch_objects_selection(int *out, int room)
{
    if (out == NULL || room <= 0)
    {
        return 0;
    }

    int count = 0;

    portENTER_CRITICAL(&xtouchObjectsMux);

    for (int i = 0; i < xtouchObjectsCount && count < room; i++)
    {
        if (!xtouchSelected[i])
        {
            continue;
        }

        out[count++] = xtouchObjects[i].id;
    }

    portEXIT_CRITICAL(&xtouchObjectsMux);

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

// The answer of a command that goes out late.
//
// The answer is left here and not given to the panel at once: the question
// of the API of BambuBuddy takes twenty seconds and more, and it is made in
// the task of the source of the status. The panel takes the answer when it
// is drawn again.
static volatile bool xtouchSkipResultLateReady = false;
static volatile bool xtouchSkipResultLate = false;

extern "C" void xtouch_objects_set_skip_result_late(bool wentOut)
{
    xtouchSkipResultLate = wentOut;
    xtouchSkipResultLateReady = true;
}

extern "C" bool xtouch_objects_take_skip_result_late(bool *wentOut)
{
    if (!xtouchSkipResultLateReady)
    {
        return false;
    }

    xtouchSkipResultLateReady = false;

    if (wentOut != NULL)
    {
        *wentOut = xtouchSkipResultLate;
    }

    return true;
}

extern "C" void xtouch_objects_on_changed(XTouchObjectsChangedCallback callback)
{
    xtouchObjectsChangedCallback = callback;
}
