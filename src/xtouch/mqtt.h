#ifndef _XLCD_MQTT
#define _XLCD_MQTT

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <new>
#include "ui/ui_msgs.h"
#include "ui/ui_loaders.h"
#include "types.h"
#include "autogrowstream.h"
#include "bbl-certs.h"
#include "buffered_client.hpp"
#include "certificate.h"
#include "client_lock.h"
#include "clock_of_day.h"
#include "internet_client.h"
#include "provisioning.h"
#include "heap.h"
#include "objects.h"
#include "mqtt_filter.hpp"
#include "mqtt_state.h"
#include "net_room.hpp"
#include "secure_client.h"
#include "tls_room.hpp"
// #include "xtouch/ams-status.hpp"

// The secure connection of the device.
//
// The connection is made when the program starts, before the scheduler of
// the system: the memory of the chip is in one piece there, and the room of
// the connection is taken from it. See the note in secure_client.h.
XtouchSecureClient xtouch_wiFiClientSecure;

// The connection of the printer is read in pieces.
//
// The report of the printer is big when it comes through a bridge of
// BambuBuddy, and the client of the core gives up on a message that stops in
// the middle. The connection underneath is the one of the chip; this one
// keeps the pieces and waits for them.
XtouchBufferedClient xtouch_bufferedClient(xtouch_wiFiClientSecure);

PubSubClient xtouch_pubSubClient(xtouch_bufferedClient);

// The lock of the connection to the printer.
//
// The connection is used by two tasks: the task of the user interface reads
// the messages of the printer and sends the commands to it, and the task of
// the try makes the connection itself.
//
// The lock keeps the two of them out of the connection at the same time. A
// connection of TLS that two tasks drive at the same time breaks in ways
// that nobody can explain: the handshake of one task is suddenly the
// handshake of the other, the message of the printer is read in half, and
// the memory of the chip is asked for while it is already given away.
//
// This lock is the lock of the CONNECTION. It is not the lock of the room of
// the chip: the reading of the messages of the printer does not want the room
// of the chip, and it must go on while the page of the setup holds the room
// for the handshake of the browser. A printer that is not read closes its
// window, and the page that is on its way then finds no room for its own
// messages.
static bool xtouch_mqtt_client_try(void)
{
    return xtouch_printer_client_lock_try();
}

// Gives the lock of the connection to the printer back.
static void xtouch_mqtt_client_give(void)
{
    xtouch_printer_client_lock_give();
}

// Takes the lock of the room of the chip and the lock of the connection to
// the printer, and waits for them.
//
// Only the task of the try waits: the connection itself is made there, and
// nothing else may touch the connection while it is made.
//
// The wait has a time of its own. The page of the setup wants the same room
// of the chip, and it must not wait for ever behind a handshake to a printer
// that is not there: the browser is told to come back a moment later.
//
// The lock of the room is taken first and the lock of the connection second,
// everywhere in the device: the two of them are always taken in that order,
// and there is no waiting that goes the other way.
static bool xtouch_mqtt_client_wait_for(uint32_t milliseconds)
{
    if (!xtouch_client_lock_wait_for(milliseconds))
    {
        return false;
    }

    if (!xtouch_printer_client_lock_try())
    {
        // The connection is in the hands of the task of the user interface,
        // which is reading a message of the printer. The room of the chip is
        // given back at once: the try is put off to the next round, and the
        // page of the setup does not wait behind it.
        xtouch_client_lock_give();

        return false;
    }

    return true;
}

// Gives the locks of the try at the printer back.
//
// The try holds the lock of the room of the chip and the lock of the
// connection to the printer: the handshake of the printer wants both.
static void xtouch_mqtt_connect_give(void)
{
    xtouch_printer_client_lock_give();
    xtouch_client_lock_give();
}

String xtouch_mqtt_request_topic;
String xtouch_mqtt_report_topic;

#include "ams.h"
#include "ams_data.hpp"
#include "device.h"
#include "datasource.h"
#include "config.h"
#include "cloud.h"

#define XTOUCH_MQTT_SERVER_TIMEOUT 20
// The watch of the quietness: a printer that says nothing for ten seconds is
// a printer that is not there, and the connection is made again. The bridge
// of the printer pushes its report every second when it is healthy (the
// measure of the computer against the bridge: one report of thirteen thousand
// bytes every second, and the answer of the ping in a millisecond), so ten
// seconds is ten missed reports — a printer that is gone.
//
// The watch was thirty seconds, and the measure of the four hours and a half
// said the thirty seconds were the largest piece of the dead time: the road
// dies, the device waits half a minute to notice, then mends, and the screen
// is dark for the whole of it. Ten seconds is still ten times the beat of the
// bridge, and it cuts the dead time of every cycle by twenty seconds.
#define XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT 10
// The measure for a connection that has not read its first report yet. The
// first report of the bridge does not always come in the first seconds after
// the connection is made, and the measure of the device said every connection
// died with zero reports when the watch was cut to ten seconds — the watch
// named the road closed before the connection was ever served. The first
// report is given the old thirty seconds, and the fast ten seconds only watch
// a connection that has been served and then went quiet.
#define XTOUCH_MQTT_FIRST_REPORT_TIMEOUT 30
#define XTOUCH_MQTT_SERVER_JSON_PARSE_SIZE 8192

// The room of the document that reads the message of the printer.
//
// The message of the printer is seven kilobytes and more, and the device
// reads a handful of keys out of it. The filter below keeps those keys and
// leaves the rest of the message alone, so the document stays small — even
// with the whole of the AMS in it: the measure of the device says the report
// of two AMS units (13 761 bytes) is read whole by the eight kilobytes, with
// no error and no growing. The report that grew is the report of the TLS
// record (the inward length, include/mbedtls/esp_config.h), and not the
// document of the reader.
//
// The document is made once, when the device starts: the memory of the chip
// is in one piece then. A document that is made for every message leaves a
// hole behind every time it is given back, and a hole is where the memory
// of the printer goes to die.
//
// The room is eight kilobytes, and the measure of the device says it is
// enough: the report of two AMS units (13 761 bytes whole) is filtered down
// to the keys the device reads, and the filtered document is read whole by
// the eight kilobytes with no error and no growing (the log of the device
// says the number of the AMS units changed, and nothing else).
//
// The doubling of the room (in the reader of the message) is a last resort
// and not a way of life: the doubled document is asked for at run time, from
// a memory of the chip that is in pieces, and it does not find its room. A
// printer of three AMS units (a filtered document above eight kilobytes)
// needs this room to be re-thought, and that is a work of its own.
#define XTOUCH_MQTT_DOCUMENT_ROOM 8192

// The room of the filter. The filter holds every key the device reads, so
// it has to be big enough for all of them: a filter that does not fit keeps
// things it should not and drops things it should keep.
#define XTOUCH_MQTT_FILTER_ROOM 2048

/* ---------------------------------------------- */
bool xtouch_mqtt_firstConnectionDone = false;
unsigned long long xtouch_mqtt_lastPushStatus = 0;

// The moment the connection was made and the number of the reports read on
// it: the log of the death of a connection says how much service it gave
// before the road died, so the hunt knows whether the road dies at the first
// report or after a minute of service.
unsigned long long xtouch_mqtt_connectedAt = 0;
uint32_t xtouch_mqtt_pushesThisConnection = 0;

// The number of the tries at the printer that failed in a row. The watch of
// the deaf link (main.cpp) mends the road sooner on this number than on the
// silence of the reports: the measure of the device says the tries fail at
// the TCP connect when the road is closed, and two failures in a row are the
// road saying so — the watch does not wait for the silence of two minutes
// and a half when the road is already closed.
uint32_t xtouch_mqtt_failStreak = 0;

// The time of the last report that was really read, and whether the
// connection with the printer was made at all since the start.
//
// The watch of the quietness (xtouch_mqtt_lastPushStatus) is given a moment
// when the connection is made, so a connection that is young is not cut
// before its first report. The watch of the deaf link (main.cpp) must not
// have that moment: it asks when the device last heard of the printer, and
// a connection that is made and then hears nothing is the deafness it looks
// for. The two watches therefore keep their own times.
unsigned long long xtouch_mqtt_lastRealPush = 0;
bool xtouch_mqtt_heardThePrinter = false;

// How long the device waits before it tries the printer again.
//
// The device does not give up on the printer and does not restart itself
// when the printer does not answer: the page of the setup has to stay
// reachable, and a printer that is switched off comes back on its own.
//
// Thirty seconds: a printer that is not there must not keep the device busy
// with handshakes that take seconds, and the page of the setup has to answer
// while the device waits.
#define XTOUCH_MQTT_RETRY 30000

// How long the try at the printer waits for the room of the chip.
//
// The page of the setup and the connection with the printer want the same
// room. A short wait means that the page is never kept waiting behind a
// printer that is not there: the try is put off and the page is served.
#define XTOUCH_MQTT_LOCK_WAIT 2000

// When the next try at the printer may be made.
static uint32_t xtouch_mqtt_nextTry = 0;

// True when the watch of the quietness of the printer has already broken the
// connection.
//
// The watch is in the loop of the user interface, and the loop goes round
// every ten milliseconds. A watch that breaks the connection every time it
// goes round takes the connection of the printer down ten times a second:
// every one of those tears down the secure connection and empties the room of
// the chip, and the printer never gets a chance to come back.
//
// The watch therefore breaks the connection once, and the wait of thirty
// seconds before the next try is what keeps the device from breaking it again
// and again.
static bool xtouch_mqtt_quietBroken = false;

// The client is only set up when the device is on a network. A device that
// waits for a phone in its own access point has no printer to talk to, and
// the failed attempts would restart it over and over again.
bool xtouch_mqtt_configured = false;

// The try at the printer is made in a task of its own.
//
// A printer that is switched off answers nothing, and the way to it takes
// seconds to give up. When the device waited for that in its own task, the
// screen would not be drawn and the touch would not answer for as long as
// the wait lasted: the device would look broken while it was only waiting
// for a printer that is not there. The try is therefore made in the
// background, and the task of the user interface goes on with its work.
static TaskHandle_t xtouch_mqtt_connectTask = NULL;

// True when the task of the try is asked to try.
static volatile bool xtouch_mqtt_connectWanted = false;

// True while the task of the try is at the printer.
static volatile bool xtouch_mqtt_connecting = false;

// True when the printer answered and the device has to come up.
//
// The screen is drawn by the task of the user interface, so the coming up
// is done there and not in the task of the try.
static volatile bool xtouch_mqtt_ready = false;

// True when the printer did not answer.
//
// The screen says so, so the user knows that the light of the chamber and
// the other commands cannot go out.
static volatile bool xtouch_mqtt_away = false;

// True when the screen has already been told that the printer is away.
//
// The screen is told once and not on every try: the printer is away for a
// while, and the screen does not have to be told again and again.
static volatile bool xtouch_mqtt_awayTold = false;

// True when the printer said no.
//
// The printer says no when the code of the user is wrong. The device does
// not ask again and again: the user has to reach the page of the setup and
// give the right code.
static volatile bool xtouch_mqtt_wrongCode = false;

// Throws away the message of the printer that was not read whole.
//
// The definition is below, with the room of the message. It is said here
// because the connection is closed in places that come before it.
static void xtouch_mqtt_throw_the_message_away(void);

// Puts the connection with the printer on hold.
//
// The room of the connection of the printer is wanted by a question to the
// internet, and the two of them do not fit in the memory of the chip at the
// same time: the question is told that there is no room for it, and the
// device says that BambuBuddy did not answer.
//
// The connection is closed here and made again after the question.
//
// The lock of the room of the chip is held by the caller, so nothing else may
// want the room of the chip while the question is made. The lock of the
// connection is taken here: the task of the user interface may be reading a
// message of the printer, and a connection of TLS that two tasks drive at the
// same time breaks in ways that nobody can explain.
//
// Returns true when there was a connection to put on hold.
static bool xtouch_mqtt_printer_hold(void)
{
    // The connection is waited for, but not for ever: the task of the user
    // interface holds it for at most the time of a read that gives up.
    if (!xtouch_printer_client_lock_wait_for(6000))
    {
        return false;
    }

    bool had = false;

    if (xtouch_pubSubClient.connected())
    {
        xtouch_pubSubClient.disconnect();
        xtouch_bufferedClient.flush();
        xtouch_mqtt_throw_the_message_away();

        // The connection is on hold: the device is not talking to the printer
        // while the question is made. That is not a failure, and the page of
        // the setup must not say that it is one.
        xtouchMqttOnHold = true;

        ConsoleInfo.println(F("[XTouch][MQTT] The connection with the printer is put on hold"));

        had = true;
    }

    xtouch_printer_client_lock_give();

    return had;
}

// Gives the connection with the printer back.
//
// The connection is made again in the background: the try takes seconds, and
// the screen of the device must go on being drawn while it is made.
static void xtouch_mqtt_printer_resume(void)
{
    xtouchMqttOnHold = false;
    xtouch_mqtt_connectWanted = true;
}

// The room of the message of the printer.
//
// The message of the printer is about nine kilobytes, and the room of it is
// taken when the MQTT of the printer is made. A device that watches the
// printer through the API of BambuBuddy never reads a message of the printer
// over MQTT, and the room of it would be twelve kilobytes of the memory of
// the chip for nothing.
//
// The room is made when the MQTT of the printer is used, and not before: the
// memory of the chip is the thing that is always too small.
XtouchAutoGrowBufferStream *xtouchMqttStream = NULL;

// Throws away the message of the printer that was not read whole.
//
// The library of the MQTT reads a message piece by piece, and it gives up on
// a message whose pieces do not come. The bytes that came stay in the room of
// the message, and the next message is read on top of them: the device then
// reads a state that is not the state of the printer, and it says so on the
// screen.
//
// A message that is half read is not a message, and it is thrown away here.
void xtouch_mqtt_throw_the_message_away()
{
    if (xtouchMqttStream != NULL)
    {
        xtouchMqttStream->flush();
    }
}

// The document that reads the message of the printer, and the filter that
// tells the reader what the device reads.
static DynamicJsonDocument *xtouch_mqtt_document = NULL;
static DynamicJsonDocument *xtouch_mqtt_filter = NULL;
static size_t xtouch_mqtt_documentRoom = XTOUCH_MQTT_DOCUMENT_ROOM;

// The place where the printer listens for commands.
//
// A printer that is watched through the cloud is reached through the broker
// of the cloud, because that is where the printer itself is. Every other
// printer is on the network of the user, on its own address.
inline const char *xtouch_mqtt_printer_host()
{
    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBU_CLOUD)
    {
        return xtouch_cloud_printer_host();
    }

    return xTouchConfig.xTouchHost;
}

// True when the device knows the printer it watches: the place of the
// printer and the code that lets it in.
//
// Without them there is nothing to connect to. The device says so and waits
// for the user to set the printer up, instead of trying and failing over and
// over again.
inline bool xtouch_mqtt_printer_ready()
{
    return xtouch_mqtt_printer_host()[0] != '\0' &&
           xTouchConfig.xTouchSerialNumber[0] != '\0' &&
           xTouchConfig.xTouchAccessCode[0] != '\0';
}

void xtouch_mqtt_sendMsg(XTOUCH_MESSAGE message, unsigned long long data = 0)
{
    XTOUCH_MESSAGE_DATA eventData;
    eventData.data = data;
    lv_msg_send(message, &eventData);
}

// Sets the topics of the printer.
//
// The configuration is not read here: the device read it when it started, and
// reading it again would throw the printer of the account of the cloud away,
// because the cloud paired after the configuration was read.
void xtouch_mqtt_topic_setup()
{
    String xtouch_device_topic = String("device/") + xTouchConfig.xTouchSerialNumber;
    xtouch_mqtt_request_topic = xtouch_device_topic + String("/request");
    xtouch_mqtt_report_topic = xtouch_device_topic + String("/report");
}

String xtouch_mqtt_parse_printer_type(String type_str)
{
    if (type_str == "3DPrinter-X1")
    {
        return "BL-P002";
    }
    else if (type_str == "3DPrinter-X1-Carbon")
    {
        return "BL-P001";
    }
    else if (type_str == "BL-P001")
    {
        return type_str;
    }
    else if (type_str == "BL-P003")
    {
        return type_str;
    }
    return "";
}

void xtouch_mqtt_update_slice_info(const char *project_id, const char *profile_id, const char *subtask_id, int plate_idx)
{
    strcpy(bambuStatus.project_id_, project_id);
    strcpy(bambuStatus.profile_id_, profile_id);
    strcpy(bambuStatus.subtask_id_, subtask_id);
}

void xtouch_mqtt_processPushStatus(JsonDocument &incomingJson)
{
    xtouch_mqtt_lastPushStatus = millis();
    xtouch_mqtt_lastRealPush = millis();
    xtouch_mqtt_pushesThisConnection++;
#ifdef XTOUCH_MQTT_TRACE
    // The printer sends its status every second or so. The line is only
    // written when the trace is asked for, so the log of the device stays
    // readable.
    ConsoleDebug.println(F("[XTouch][MQTT] ProcessPushStatus"));
#endif

    if (incomingJson != NULL && incomingJson.containsKey("print"))
    {
        // #pragma region printing

        if (incomingJson["print"].containsKey("print_type"))
        {
            strcpy(bambuStatus.print_type, incomingJson["print"]["print_type"]);
        }
        if (incomingJson["print"].containsKey("home_flag"))
        {
            bambuStatus.home_flag, incomingJson["print"]["home_flag"].as<int>();
        }

        if (incomingJson["print"].containsKey("hw_switch_state"))
        {
            bambuStatus.hw_switch_state = incomingJson["print"]["hw_switch_state"].as<int>();
        }

        if (incomingJson["print"].containsKey("mc_remaining_time"))
        {
            if (incomingJson["print"]["mc_remaining_time"].is<String>())
            {
                String timeStr = incomingJson["print"]["mc_remaining_time"].as<String>();

                bambuStatus.mc_left_time = atoi(timeStr.c_str()) * 60;
            }
            else if (incomingJson["print"]["mc_remaining_time"].is<int>())
            {
                bambuStatus.mc_left_time = incomingJson["print"]["mc_remaining_time"].as<int>() * 60;
            }
        }

        if (incomingJson["print"].containsKey("mc_percent"))
        {
            if (incomingJson["print"]["mc_percent"].is<String>())
                bambuStatus.mc_print_percent = atoi(incomingJson["print"]["mc_percent"].as<String>().c_str());
            else if (incomingJson["print"]["mc_percent"].is<int>())
                bambuStatus.mc_print_percent = incomingJson["print"]["mc_percent"].as<int>();
        }

        if (incomingJson["print"].containsKey("mc_print_sub_stage"))
        {
            bambuStatus.mc_print_sub_stage = incomingJson["print"]["mc_print_sub_stage"].as<int>();
        }

        if (incomingJson["print"].containsKey("mc_print_stage"))
        {
            if (incomingJson["print"]["mc_print_stage"].is<String>())
                bambuStatus.mc_print_stage = atoi(incomingJson["print"]["mc_print_stage"].as<String>().c_str());
            if (incomingJson["print"]["mc_print_stage"].is<int>())
                bambuStatus.mc_print_stage = incomingJson["print"]["mc_print_stage"].as<int>();
        }

        if (incomingJson["print"].containsKey("mc_print_error_code"))
        {
            if (incomingJson["print"]["mc_print_error_code"].is<int>())
                bambuStatus.mc_print_error_code = incomingJson["print"]["mc_print_error_code"].as<int>();
        }

        if (incomingJson["print"].containsKey("mc_print_line_number"))
        {
            if (incomingJson["print"]["mc_print_line_number"].is<String>())
            {
                String mc_print_line_number_str = incomingJson["print"]["mc_print_line_number"].as<String>();
                if (mc_print_line_number_str != "")
                {
                    bambuStatus.mc_print_line_number = atoi(mc_print_line_number_str.c_str());
                }
            }
        }

        if (incomingJson["print"].containsKey("print_error"))
        {
            if (incomingJson["print"]["print_error"].is<int>())
            {
                char prefix_str[9];
                bambuStatus.print_error = incomingJson["print"]["print_error"].as<int>();
                sprintf(prefix_str, "%08X", bambuStatus.print_error);

                if (xtouch_errors_isKeyPresent(prefix_str, device_error_keys, device_error_length))
                {
                    hms_enqueue(incomingJson["print"]["print_error"].as<unsigned long long>());
                    xtouch_mqtt_sendMsg(XTOUCH_ON_ERROR, 0);
                }
            }
        }

        // #pragma endregion

        // #pragma region online
        // #pragma endregion

        // #pragma region print_task
        if (incomingJson["print"].containsKey("printer_type"))
        {
            strcpy(bambuStatus.printer_type, xtouch_mqtt_parse_printer_type(incomingJson["print"]["printer_type"].as<String>()).c_str());
        }

        if (incomingJson["print"].containsKey("subtask_name"))
        {
            strcpy(bambuStatus.subtask_name, incomingJson["print"]["subtask_name"]);
        }

        if (incomingJson["print"].containsKey("layer_num"))
        {
            bambuStatus.current_layer = incomingJson["print"]["layer_num"].as<int>();
        }

        if (incomingJson["print"].containsKey("total_layer_num"))
        {
            bambuStatus.total_layers = incomingJson["print"]["total_layer_num"].as<int>();
        }

        if (incomingJson["print"].containsKey("gcode_state"))
        {
            xtouch_device_set_print_state(incomingJson["print"]["gcode_state"].as<String>());
        }

        // The bits of what the printer can do.
        //
        // The bit forty-nine of them says that the printer can skip the
        // objects of the plate. The bits come as a number or as a text with
        // the number in it.
        if (incomingJson["print"].containsKey("fun"))
        {
            JsonVariant fun = incomingJson["print"]["fun"];

            if (fun.is<const char*>())
            {
                bambuStatus.print_fun = strtoull(fun.as<const char*>(), NULL, 10);
            }
            else
            {
                bambuStatus.print_fun = fun.as<unsigned long long>();
            }

            bambuStatus.print_fun_known = true;
        }

        // The objects of the plate that are skipped.
        //
        // The printer replaces the list every time it sends one, so an
        // object that is not in it any more is not skipped any more.
        if (incomingJson["print"].containsKey("s_obj"))
        {
            JsonVariant skipped = incomingJson["print"]["s_obj"];

            if (skipped.is<JsonArray>())
            {
                int ids[XTOUCH_OBJECTS_MAX];
                int count = 0;

                for (JsonVariant value : skipped.as<JsonArray>())
                {
                    if (count >= XTOUCH_OBJECTS_MAX)
                    {
                        break;
                    }

                    ids[count++] = value.as<int>();
                }

                xtouch_objects_report_skipped(ids, count);
            }
        }

        if (incomingJson["print"].containsKey("queue_number"))
        {
            bambuStatus.queue_number = incomingJson["print"]["queue_number"].as<int>();
        }

        if (incomingJson["print"].containsKey("task_id"))
        {
            strcpy(bambuStatus.task_id, incomingJson["print"]["task_id"]);
        }

        if (incomingJson["print"].containsKey("gcode_file"))
        {
            strcpy(bambuStatus.gcode_file, incomingJson["print"]["gcode_file"]);
        }

        if (incomingJson["print"].containsKey("gcode_file_prepare_percent"))
        {
            String percent_str = incomingJson["print"]["gcode_file_prepare_percent"].as<String>();
            if (percent_str != "")
            {
                bambuStatus.gcode_file_prepare_percent = atoi(percent_str.c_str());
            }
        }

        if (incomingJson["print"].containsKey("project_id") && incomingJson["print"].containsKey("profile_id") && incomingJson["print"].containsKey("subtask_id"))
        {
            String obj_subtask_id_string = incomingJson["print"]["subtask_id"].as<String>();
            strcpy(bambuStatus.obj_subtask_id, obj_subtask_id_string.c_str());

            int plate_index = -1;
            /* parse local plate_index from task */
            if (obj_subtask_id_string == "0" && incomingJson["print"]["profile_id"].as<String>() != "0")
            {
                if (incomingJson["print"].containsKey("gcode_file"))
                {
                    String gcode_file_string = incomingJson["print"]["gcode_file"].as<String>();
                    strcpy(bambuStatus.gcode_file, incomingJson["print"]["gcode_file"]);

                    int idx_start = gcode_file_string.lastIndexOf("_") + 1;
                    int idx_end = gcode_file_string.lastIndexOf(".");
                    if (idx_start > 0 && idx_end > idx_start)
                    {
                        plate_index = atoi(gcode_file_string.substring(idx_start, idx_end - idx_start).c_str());
                        bambuStatus.plate_index = plate_index;
                    }
                }
            }
            xtouch_mqtt_update_slice_info(incomingJson["print"]["project_id"], incomingJson["print"]["profile_id"], incomingJson["print"]["subtask_id"], plate_index);

            strcpy(bambuStatus.task_id, incomingJson["print"]["subtask_id"]);
        }
        // #pragma region print_task

        // #pragma region status

        if (incomingJson["print"].containsKey("bed_temper"))
        {
            bambuStatus.bed_temper = incomingJson["print"]["bed_temper"].as<double>();
            xtouch_mqtt_sendMsg(XTOUCH_ON_BED_TEMP, bambuStatus.bed_temper);
        }

        if (incomingJson["print"].containsKey("bed_target_temper"))
        {
            bambuStatus.bed_target_temper = incomingJson["print"]["bed_target_temper"].as<double>();
            xtouch_mqtt_sendMsg(XTOUCH_ON_BED_TARGET_TEMP, bambuStatus.bed_target_temper);
        }

        if (incomingJson["print"].containsKey("frame_temper"))
        {
            bambuStatus.frame_temp = incomingJson["print"]["frame_temper"].as<double>();
        }

        if (incomingJson["print"].containsKey("nozzle_temper"))
        {
            bambuStatus.nozzle_temper = incomingJson["print"]["nozzle_temper"].as<double>();
            xtouch_mqtt_sendMsg(XTOUCH_ON_NOZZLE_TEMP, bambuStatus.nozzle_temper);
        }

        if (incomingJson["print"].containsKey("nozzle_target_temper"))
        {
            bambuStatus.nozzle_target_temper = incomingJson["print"]["nozzle_target_temper"].as<double>();
            xtouch_mqtt_sendMsg(XTOUCH_ON_NOZZLE_TARGET_TEMP, bambuStatus.nozzle_target_temper);
        }

        if (incomingJson["print"].containsKey("chamber_temper"))
        {
            bambuStatus.chamber_temper = incomingJson["print"]["chamber_temper"].as<double>();
            xtouch_mqtt_sendMsg(XTOUCH_ON_CHAMBER_TEMP, bambuStatus.chamber_temper);
        }

        // link_th
        // link_ams
        if (incomingJson["print"].containsKey("wifi_signal"))
        {
            String wifi_signal = incomingJson["print"]["wifi_signal"].as<String>();
            wifi_signal.replace("dBm", "");
            bambuStatus.wifi_signal = abs(wifi_signal.toInt());
            xtouch_mqtt_sendMsg(XTOUCH_ON_WIFI_SIGNAL, bambuStatus.wifi_signal);
        }

        if (incomingJson["print"].containsKey("fan_gear"))
        {
            uint32_t fan_gear = incomingJson["print"]["fan_gear"].as<uint32_t>();
            bambuStatus.cooling_fan_speed = (int)((fan_gear & 0x000000FF) >> 0);
            bambuStatus.big_fan1_speed = (int)((fan_gear & 0x0000FF00) >> 8);
            bambuStatus.big_fan2_speed = (int)((fan_gear & 0x00FF0000) >> 16);
            xtouch_mqtt_sendMsg(XTOUCH_ON_PART_FAN_SPEED, bambuStatus.cooling_fan_speed);
            xtouch_mqtt_sendMsg(XTOUCH_ON_PART_AUX_SPEED, bambuStatus.big_fan1_speed);
            xtouch_mqtt_sendMsg(XTOUCH_ON_PART_CHAMBER_SPEED, bambuStatus.big_fan2_speed);
        }
        else
        {
            if (incomingJson["print"].containsKey("cooling_fan_speed"))
            {
                int speed = incomingJson["print"]["cooling_fan_speed"].as<int>();
                bambuStatus.cooling_fan_speed = round(floor(speed / float(1.5)) * float(25.5));
                xtouch_mqtt_sendMsg(XTOUCH_ON_PART_FAN_SPEED, bambuStatus.cooling_fan_speed);
            }

            if (incomingJson["print"].containsKey("big_fan1_speed"))
            {
                int speed = incomingJson["print"]["big_fan1_speed"].as<int>();
                bambuStatus.big_fan1_speed = round(floor(speed / float(1.5)) * float(25.5));
                xtouch_mqtt_sendMsg(XTOUCH_ON_PART_AUX_SPEED, bambuStatus.big_fan1_speed);
            }

            if (incomingJson["print"].containsKey("big_fan2_speed"))
            {
                int speed = incomingJson["print"]["big_fan2_speed"].as<int>();
                bambuStatus.big_fan2_speed = round(floor(speed / float(1.5)) * float(25.5));
                xtouch_mqtt_sendMsg(XTOUCH_ON_PART_CHAMBER_SPEED, bambuStatus.big_fan2_speed);
            }
        }

        // heatbreak_fan_speed

        if (incomingJson["print"].containsKey("spd_lvl"))
        {
            bambuStatus.printing_speed_lvl = incomingJson["print"]["spd_lvl"].as<int>();
        }

        if (incomingJson["print"].containsKey("spd_mag"))
        {
            bambuStatus.printing_speed_mag = incomingJson["print"]["spd_mag"].as<int>();
        }

        // stg
        // stg_cur
        // filam_bak
        // mess_production_state
        // lifecycle

        if (incomingJson["print"].containsKey("lights_report"))
        {

            if (incomingJson["print"]["lights_report"][0].containsKey("mode"))
            {
                XTOUCH_MESSAGE_DATA eventData;
                if (incomingJson["print"]["lights_report"][0]["mode"] == "on")
                {
                    bambuStatus.chamberLed = true;
                    eventData.data = 1;
                }
                else
                {
                    bambuStatus.chamberLed = false;
                    eventData.data = 0;
                }
                lv_msg_send(XTOUCH_ON_LIGHT_REPORT, &eventData);
            }
        }

        // sdcard

        // #pragma endregion

        if (incomingJson["print"].containsKey("nozzle_diameter"))
        {
            if (incomingJson["print"]["nozzle_diameter"].is<float>())
            {
                bambuStatus.nozzle_diameter = incomingJson["print"]["nozzle_diameter"].as<float>();
            }
            else if (incomingJson["print"]["nozzle_diameter"].is<String>())
            {
                bambuStatus.nozzle_diameter = incomingJson["print"]["nozzle_diameter"].as<String>().toFloat();
            }
        }

        // #pragma region upgrade
        // #pragma endregion

        // #pragma region  camera
        if (incomingJson["print"].containsKey("ipcam"))
        {

            if (incomingJson["print"]["ipcam"].containsKey("ipcam_record"))
            {
                bambuStatus.camera_recording_when_printing = incomingJson["ipcam"]["ipcam_record"].as<String>() == "enable";
            }
            if (incomingJson["print"]["ipcam"].containsKey("timelapse"))
            {
                bambuStatus.camera_timelapse = incomingJson["print"]["ipcam"]["timelapse"].as<String>() == "enable";
            }
            if (incomingJson["print"]["ipcam"].containsKey("ipcam_dev"))
            {
                bambuStatus.has_ipcam = incomingJson["print"]["ipcam"]["ipcam_dev"].as<String>() == "1";
            }
            xtouch_mqtt_sendMsg(XTOUCH_ON_IPCAM);
        }

        // xcam

        // #pragma endregion

        // #pragma region hms
        if (incomingJson["print"].containsKey("hms"))
        {
            if (incomingJson["print"]["hms"].is<JsonArray>())
            {

                for (JsonVariant value : incomingJson["print"]["hms"].as<JsonArray>())
                {
                    JsonObject element = value.as<JsonObject>();
                    unsigned attr = element["attr"].as<unsigned>();
                    unsigned code = element["code"].as<unsigned>();
                    int module_id;
                    unsigned module_num;
                    unsigned part_id;
                    unsigned reserved;
                    int msg_level;
                    int msg_code;
                    unsigned int model_id_int = (attr >> 24) & 0xFF;
                    if (model_id_int < MODULE_MAX)
                        module_id = model_id_int;
                    else
                        module_id = MODULE_UKNOWN;
                    module_num = (attr >> 16) & 0xFF;
                    part_id = (attr >> 8) & 0xFF;
                    reserved = (attr >> 0) & 0xFF;
                    unsigned msg_level_int = code >> 16;
                    if (msg_level_int < HMS_MSG_LEVEL_MAX)
                        msg_level = msg_level_int;
                    else
                        msg_level = HMS_UNKNOWN;
                    msg_code = code & 0xFFFF;

                    char buffer[17];
                    sprintf(buffer, "%02X%02X%02X00000%01X%04X",
                            module_id,
                            module_num,
                            part_id,
                            msg_level,
                            msg_code);

                    char *endPtr;

                    unsigned long long intValue = strtoull(buffer, &endPtr, 16);

                    if (xtouch_errors_isKeyPresent(buffer, hms_error_values, hms_error_length))
                    {
                        hms_enqueue(intValue);
                        xtouch_mqtt_sendMsg(XTOUCH_ON_ERROR, 0);
                    }
                }
            }
        }

        // #pragma endregion

        // #pragma region push_ams
        //
        // The printer puts the state of the ams under the print. A Bambuddy
        // puts it at the root of the message. The device reads both, so the
        // state is the same whichever printer it watches.
        JsonVariant amsState = incomingJson["print"]["ams"];
        bool amsPresent = amsState.containsKey("ams_exist_bits") || amsState.containsKey("ams");

        if (!amsPresent && incomingJson.containsKey("ams"))
        {
            amsState = incomingJson["ams"];
            amsPresent = amsState.containsKey("ams_exist_bits") || amsState.containsKey("ams");
        }

        if (amsPresent)
        {
            // amsStatus.processAmsStatus(incomingJson["print"].as<JsonObject>());

            if (amsState.containsKey("ams_exist_bits"))
            {
                // The masks are hexadecimal strings.
                bambuStatus.ams_exist_bits = xtouch_ams_exist_bits(amsState["ams_exist_bits"]);
            }

            if (incomingJson.containsKey("ams_status"))
            {
                int ams_status = incomingJson["ams_status"].as<int>();
                xtouch_ams_parse_status(ams_status);
            }

            if (amsState.containsKey("ams"))
            {

                JsonArray array = amsState["ams"].as<JsonArray>();
                bambuStatus.ams = array.size() > 0;
                xtouch_mqtt_sendMsg(XTOUCH_ON_AMS, array.size() > 0 ? 1 : 0);
                xtouch_ams_parse_units(array, xtouch_ams_exist_bits(amsState["tray_exist_bits"]));

                if (incomingJson["print"].containsKey("vt_tray"))
                {
                    xtouch_ams_parse_vt_tray(incomingJson["print"]["vt_tray"]);
                }
                else if (incomingJson.containsKey("vt_tray"))
                {
                    xtouch_ams_parse_vt_tray(incomingJson["vt_tray"]);
                }

                long int last_ams_exist_bits = bambuStatus.ams_exist_bits;
                long int last_tray_exist_bits = bambuStatus.tray_exist_bits;
                long int last_is_bbl_bits = bambuStatus.tray_is_bbl_bits;
                long int last_read_done_bits = bambuStatus.tray_read_done_bits;
                long int last_ams_version = bambuStatus.ams_version;

                if (amsState.containsKey("ams_exist_bits"))
                {
                    bambuStatus.ams_exist_bits = xtouch_ams_exist_bits(amsState["ams_exist_bits"]);
                }
                if (amsState.containsKey("tray_exist_bits"))
                {
                    bambuStatus.tray_exist_bits = xtouch_ams_exist_bits(amsState["tray_exist_bits"]);
                }
                if (amsState.containsKey("tray_read_done_bits"))
                {
                    bambuStatus.tray_read_done_bits = xtouch_ams_exist_bits(amsState["tray_read_done_bits"]);
                }
                if (amsState.containsKey("tray_reading_bits"))
                {
                    bambuStatus.tray_reading_bits = xtouch_ams_exist_bits(amsState["tray_reading_bits"]);
                    bambuStatus.ams_support_use_ams = true;
                }
                if (amsState.containsKey("tray_is_bbl_bits"))
                {
                    bambuStatus.tray_is_bbl_bits = xtouch_ams_exist_bits(amsState["tray_is_bbl_bits"]);
                }
                if (amsState.containsKey("version"))
                {
                    if (amsState["version"].is<int>())
                    {

                        bambuStatus.ams_version = amsState["version"].as<int>();
                    }
                }
                if (amsState.containsKey("tray_now"))
                {
                    xtouch_ams_parse_tray_now_json(amsState["tray_now"]);
                }
                if (amsState.containsKey("tray_tar"))
                {
                    bambuStatus.m_tray_tar = amsState["tray_tar"].as<int>();
                }
                if (amsState.containsKey("ams_rfid_status"))
                {
                    bambuStatus.ams_rfid_status = amsState["ams_rfid_status"].as<int>();
                }

                if (amsState.containsKey("humidity"))
                {
                    if (amsState["humidity"].is<String>())
                    {
                        String humidity_str = amsState["humidity"].as<String>();

                        bambuStatus.ams_humidity = atoi(humidity_str.c_str());
                    }
                }
                if (amsState.containsKey("insert_flag") || amsState.containsKey("power_on_flag") || amsState.containsKey("calibrate_remain_flag"))
                {
                    if (bambuStatus.ams_user_setting_hold_count > 0)
                    {
                        bambuStatus.ams_user_setting_hold_count--;
                    }
                    else
                    {
                        if (amsState.containsKey("insert_flag"))
                        {
                            bambuStatus.ams_insert_flag = amsState["insert_flag"].as<bool>();
                        }
                        if (amsState.containsKey("power_on_flag"))
                        {
                            bambuStatus.ams_power_on_flag = amsState["power_on_flag"].as<bool>();
                        }
                        if (amsState.containsKey("calibrate_remain_flag"))
                        {
                            bambuStatus.ams_calibrate_remain_flag = amsState["calibrate_remain_flag"].as<bool>();
                        }
                    }
                }

                if (bambuStatus.ams_exist_bits != last_ams_exist_bits || last_tray_exist_bits != last_tray_exist_bits || bambuStatus.tray_is_bbl_bits != last_is_bbl_bits || bambuStatus.tray_read_done_bits != last_read_done_bits || last_ams_version != bambuStatus.ams_version)
                {
                    bambuStatus.is_ams_need_update = true;
                    xtouch_mqtt_sendMsg(XTOUCH_ON_AMS_BITS, 0);
                }
            }
        }

        // vt_tray
        if (incomingJson["print"].containsKey("vt_tray"))
        {
            bambuStatus.ams_support_virtual_tray = true;
        }
        else
        {
            bambuStatus.ams_support_virtual_tray = false;
        }
        // #pragma endregion

        if (incomingJson["print"].containsKey("gcode_state") ||
            incomingJson["print"].containsKey("layer_num") ||
            incomingJson["print"].containsKey("total_layer_num") ||
            incomingJson["print"].containsKey("mc_remaining_time") ||
            incomingJson["print"].containsKey("mc_percent") ||
            incomingJson["print"].containsKey("spd_lvl") ||
            incomingJson["print"].containsKey("spd_mag"))
        {

            xtouch_mqtt_sendMsg(XTOUCH_ON_PRINT_STATUS);
        }
    }
}

// Does what the device does with a message of the printer.
//
// The message is read and the parts of it the device knows are put in the
// state of the printer.
static void xtouch_mqtt_handleMessage(JsonDocument &incomingJson)
{
    if (incomingJson.containsKey("print") && incomingJson["print"].containsKey("command"))
    {

        String command = incomingJson["print"]["command"].as<String>();

        if (command == "push_status")
        {
            xtouch_mqtt_processPushStatus(incomingJson);
        }
        else if (command == "gcode_line")
        {
            ConsoleDebug.println(F("[XTouch][MQTT] gcode_line ack"));
        }

        // project_file
        // ams_filament_setting
        // xcam_control_set
        // print_option
        // extrusion_cali | flowrate_cali
        // extrusion_cali_set
        // extrusion_cali_sel
        // extrusion_cali_get
        // extrusion_cali_get_result
        // flowrate_get_result
    }

    // info

    if (incomingJson.containsKey("camera"))
    {
        if (incomingJson["camera"].containsKey("command"))
        {
            if (incomingJson["camera"]["command"].as<String>() == "ipcam_timelapse")
            {
                bambuStatus.camera_timelapse = incomingJson["camera"]["control"].as<String>() == "enable";
            }
            else if (incomingJson["camera"]["command"].as<String>() == "ipcam_record_set")
            {
                bambuStatus.camera_recording_when_printing = incomingJson["camera"]["control"].as<String>() == "enable";
            }
            xtouch_mqtt_sendMsg(XTOUCH_ON_IPCAM);
        }
    }

    // upgrade
    // event info
}

// Builds the filter that tells the reader which part of the message the
// device reads.
//
// The printer sends the whole of its state in every message: seven
// kilobytes of it, of which the device reads a handful of keys. The filter
// is what keeps the rest of the message out of the document.
void xtouch_mqtt_build_filter()
{
    if (xtouch_mqtt_filter == NULL)
    {
        xtouch_mqtt_filter = new DynamicJsonDocument(XTOUCH_MQTT_FILTER_ROOM);
    }
    else
    {
        xtouch_mqtt_filter->clear();
    }

    if (xtouch_mqtt_fill_filter(*xtouch_mqtt_filter))
    {
        // A filter that does not fit keeps things it should not and drops
        // things it should keep, and the device would read a state that is
        // not the state of the printer.
        ConsoleError.println(F("[XTouch][MQTT] The filter of the message does not fit"));
    }
}

// Takes the room of the message of the printer.
//
// The room is made when the MQTT of the printer is really used. A device that
// watches the printer through the API of BambuBuddy never reads a message of
// the printer over MQTT, and the room of it would be the memory of the chip
// for nothing: the room of the reader is eight kilobytes and the room of the
// filter is two.
//
// The stream of the message is not made any more. The room of the buffer of
// the library holds the whole of the report (fifteen kilobytes, at the setup
// of the client), and the callback reads the message where the library hands
// it over. The stream took fourteen kilobytes of the memory of the chip and
// wrote every byte of the report into it, one at a time — two hundred and
// fourteen milliseconds a report, and the screen waited for every byte of
// it. The fourteen kilobytes are the room that the task of the try stands
// on: the measure of the device says the task of eight kilobytes could not
// be made while the stream stood in the way, and the device came up with a
// page and no printer at all.
//
// The room is taken while the memory of the chip is still in one piece, which
// is at the start of the device.
//
// Returns false when the memory of the chip did not give the room.
static bool xtouch_mqtt_take_the_room()
{
    xtouch_mqtt_build_filter();

    if (xtouch_mqtt_filter == NULL)
    {
        ConsoleError.println(F("[XTouch][MQTT] There is no room for the filter of the message of the printer"));
        return false;
    }

    if (xtouch_mqtt_document == NULL)
    {
        xtouch_mqtt_document = new (std::nothrow) DynamicJsonDocument(XTOUCH_MQTT_DOCUMENT_ROOM);

        if (xtouch_mqtt_document == NULL)
        {
            ConsoleError.println(F("[XTouch][MQTT] There is no room for the reader of the message of the printer"));
            return false;
        }
    }

    return true;
}

// Takes the room of the reader of the message of the printer.
//
// The reader is made before the page of the setup takes its own room. The
// memory of the chip is in one piece at the start of the device, and both
// the reader and the page need a big piece of it: what is left when the
// page has taken its piece is a heap of small pieces, and the reader
// cannot be made out of small pieces.
//
// The room is given back when the device has no printer to watch.
void xtouch_mqtt_prepare()
{
    // The lock of the connection is made here, before anything else.
    //
    // The connection to the printer is used by two tasks, and the lock is
    // what keeps them out of it at the same time. The questions of the
    // device to the internet take the same lock.
    xtouch_client_lock_make();

    // A device that watches the printer through the API of BambuBuddy does
    // not read a message of the printer over MQTT, and the room of the
    // message is twenty-two kilobytes that the API needs more.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        return;
    }

    if (!xtouch_mqtt_take_the_room())
    {
        return;
    }

#ifdef XTOUCH_MQTT_TRACE
    ConsoleError.printf("[TRACE] the reader of the printer took its room: %d bytes free, %d in one piece\n",
                        (int)ESP.getFreeHeap(),
                        (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
#endif
}

// Reads the message of the printer.
//
// The message is read once, into a document that is made when the device
// starts and used for every message that comes. The document grows when a
// message needs more room than it has, which happens when the printer has
// more than one ams.
void xtouch_mqtt_parseMessage(const uint8_t *payload, size_t length)
{
#ifdef XTOUCH_MQTT_TRACE
    // The printer sends its status every second or so. The line is only
    // written when the trace is asked for, so the log of the device stays
    // readable.
    ConsoleDebug.println(F("[XTouch][MQTT] ParseMessage"));
#endif

    // The room of the message is taken when the MQTT of the printer is
    // really used.
    //
    // The device may have been set up to watch the printer through the API of
    // BambuBuddy, which does not read a message of the printer over MQTT, and
    // then be set up again to watch the printer itself. The room is taken at
    // that moment.
    if (xtouch_mqtt_document == NULL || xtouch_mqtt_filter == NULL)
    {
        if (!xtouch_mqtt_take_the_room())
        {
            return;
        }
    }

    for (int attempt = 0; attempt < 3; attempt++)
    {
        if (xtouch_mqtt_document == NULL || xtouch_mqtt_document->capacity() < xtouch_mqtt_documentRoom)
        {
            delete xtouch_mqtt_document;
            xtouch_mqtt_document = new (std::nothrow) DynamicJsonDocument(xtouch_mqtt_documentRoom);

            if (xtouch_mqtt_document == NULL)
            {
                ConsoleError.println(F("[XTouch][MQTT] There is no room for the reader of the message of the printer"));
                return;
            }
        }

        // The message is read as it is: a reader that may change the
        // message would leave a message that is not a message behind.
        uint32_t readingStart = millis();

        auto deserializeError = deserializeJson(*xtouch_mqtt_document, payload, length,
                                                DeserializationOption::Filter(*xtouch_mqtt_filter));

        uint32_t readingTook = millis() - readingStart;

        if (readingTook > 100)
        {
            Serial.printf("[XTouch][MQTT] the reading of the message took %u ms (%u bytes)\n",
                          (unsigned)readingTook, (unsigned)length);
        }

#ifdef XTOUCH_DEBUG_STACK
        // How much of the stack of the task was left after the reader of the
        // message.
        //
        // The reader walks the message with a recursion that is as deep as the
        // message is nested, and the stack of the task is not big. The device
        // stopped with "LoadProhibited" in the clock of the system right after
        // a message that did not fit in the reader, and the number of bytes
        // that were left is the number that says whether the reader went past
        // the end of the stack.
        ConsoleError.printf("[TRACE][STACK] the reader of the message: %d bytes of the stack of "
                            "the task are left\n",
                            (int)uxTaskGetStackHighWaterMark(NULL));
#endif

        if (!deserializeError)
        {
#ifdef XTOUCH_MQTT_TRACE
            ConsoleError.printf("[TRACE] parsed room=%u used=%u len=%u print=%d command=%d ams=%d\n",
                                (unsigned)xtouch_mqtt_document->capacity(),
                                (unsigned)xtouch_mqtt_document->memoryUsage(),
                                (unsigned)length,
                                (int)xtouch_mqtt_document->containsKey("print"),
                                (int)xtouch_mqtt_document->containsKey("print") &&
                                        xtouch_mqtt_document->containsKey("print") &&
                                        (*xtouch_mqtt_document)["print"].containsKey("command"),
                                (int)xtouch_mqtt_document->containsKey("print") &&
                                        (*xtouch_mqtt_document)["print"].containsKey("ams"));
#endif
            xtouch_mqtt_handleMessage(*xtouch_mqtt_document);
            return;
        }

        if (deserializeError != DeserializationError::NoMemory)
        {
            // The reason is told, so a message that does not parse can be
            // looked at instead of guessed at.
            ConsoleError.printf("[XTouch][MQTT] ParseMessage deserializeJson failed: %s (%d bytes)\n",
                                deserializeError.c_str(), (int)length);
            return;
        }

        // The message is bigger than the document: the document gets more
        // room and the message is read again.
        xtouch_mqtt_documentRoom = xtouch_mqtt_documentRoom * 2;
    }

    ConsoleError.printf("[XTouch][MQTT] The message of the printer does not fit in the memory "
                        "(%d bytes, room %u, %d bytes free, %d in one piece)\n",
                        (int)length, (unsigned)xtouch_mqtt_documentRoom, (int)ESP.getFreeHeap(),
                        (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
}

// The report of the printer arrives with the head of it in the stream, and
// the head is not a mistake: it is the reason the report can be read.
//
// The bridge of the printer sends the report as a message of QoS 2, and the
// message of the bridge has no room for the number of the message: the two
// bytes where the number goes carry the head of the document itself — the
// byte { and the byte of the new line (the number reads 31498, and 31498 is
// { and a new line). The body of the message is the document without its
// outer braces.
//
// The library of MQTT that this firmware uses knows QoS 0 and QoS 1, and it
// takes a message of QoS 2 for a message of QoS 0: it does not skip the two
// bytes of the number, and it does not answer the number. So the two bytes
// of the head of the document stay in the stream in front of the body, and
// the document is read whole: { and the new line, and then the body with its
// keys. The measure of the device says the reader reads the report of two AMS
// units this way (13 700 bytes in the stream, the document has the keys of
// the print and of the AMS).
//
// **A QoS 2 that is answered and skipped would break the status of the
// device**: the body without its head is a document without its opening
// brace, and the reader would refuse it. Whoever gives the library of MQTT a
// QoS 2 must give it the head of the document back, or must add the brace
// before the body is read.
void xtouch_pubSubClient_streamCallback(char *topic, byte *payload, unsigned int length)
{
    // The message is read where the library hands it over: the room of the
    // buffer holds the whole of the report (see the setup of the client),
    // and the message comes whole — with the head of it, the brace and the
    // new line that the bridge of the printer puts where the number of the
    // message goes (the note of the QoS 2 above). The stream of bytes, one
    // at a time, is gone: it took two hundred and fourteen milliseconds a
    // report, and the screen waited for every byte of it.
    //
    // A message that does not fit in the room of the buffer is thrown away
    // by the library before it comes here, and a message with a hole in it
    // never reaches the reader.
    //
    // The name of the topic is not read: the device watches one printer, and
    // the printer has one report.
    (void)topic;

    xtouch_mqtt_parseMessage(payload, length);
}

const char *xtouch_mqtt_generateRandomKey(int keyLength)
{
    char charset[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    static char key[17];

    for (int i = 0; i < keyLength; i++)
    {
        int randomIndex = random(sizeof(charset) - 1);
        key[i] = charset[randomIndex];
    }

    key[keyLength] = '\0';

    return key;
}

void xtouch_mqtt_onMqttReady()
{
    if (!xtouch_mqtt_firstConnectionDone)
    {
        // The device comes up as soon as it is set up. The printer may be
        // away: the device waits for it in the background, and the screen
        // that is showing stays as it is.
        if (introScreenIsAlive())
        {
            loadScreen(0);
            xtouch_screen_startScreenTimer();
        }
    }
    xtouch_mqtt_firstConnectionDone = true;
}

// Makes one try at the printer.
//
// The device does not wait for the printer here: a printer that is switched
// off must not stop the rest of the device. The page of the setup has to
// stay reachable while the printer is away, so the try is short and the
// next one comes later.
//
// This is made in the task of the try, so it may not touch the screen: the
// screen belongs to the task of the user interface. What the screen has to
// know is said with the flags below.
//
// Returns true when the printer answered.
bool xtouch_mqtt_connect()
{
    ConsoleInfo.println(F("[XTouch][MQTT] Connecting"));

    // The room of the connection of the printer is its own.
    //
    // The room of the chip holds the pieces of the printer and the pieces of
    // the browser, but the memory of the chip does not hold two handshakes at
    // once: an open connection of the printer leaves the biggest piece of the
    // memory of the chip at 2292 bytes, and the handshake of a browser needs a
    // great deal more in one piece. So the two of them do not talk at the same
    // time: the printer is put on hold while a browser is on the page of the
    // setup, and it is made again when the browser is gone.
    //
    // The watch makes no try at the printer while the page is being served
    // (the check is in the loop of the watch), so a try made here is a try
    // made when no browser is on the page.

    // The connection belongs to this task until it is done.
    //
    // The task of the user interface reads the messages of the printer and
    // sends the commands to it, and it may not do that while the handshake
    // is being made: the handshake and the reading of a message both work
    // on the same pieces of memory, and two tasks in them at the same time
    // break the connection in ways that nobody can explain.
    // The wait is short: the page of the setup wants the same room of the
    // chip, and a printer that is not there must not keep the page waiting
    // behind a handshake that takes seconds. When the room is taken by the
    // page, the try is put off to the next round.
    if (!xtouch_mqtt_client_wait_for(XTOUCH_MQTT_LOCK_WAIT))
    {
        ConsoleInfo.println(F("[XTouch][MQTT] The connection with the printer is not free; "
                               "the try is put off to the next round"));

        return false;
    }

    String clientId = "XTOUCH-CLIENT-" + String(xtouch_mqtt_generateRandomKey(16));

    // The clock of the chip first.
    //
    // The certificate of the printer is good when the time of the day of the
    // chip is inside the time that the certificate is good for, and a chip
    // whose clock says the first of January of 1970 refuses every certificate
    // of the world. The printer would then be said to have refused the
    // certificate of the user, when the printer refused nothing and the
    // clock of the chip is wrong.
    //
    // The device does not wait here: the question for the name of the
    // certificate of the printer is made without checking the certificate,
    // and the dates of that certificate give the time of the day to the chip.
    if (!xtouch_clock_is_known())
    {
        ConsoleInfo.println(F("[XTouch][MQTT] The device does not know the time of the day yet; "
                               "the printer will give it"));
    }

    // The connection of the questions to the internet gives the room of the
    // chip back.
    //
    // The room of a secure connection is about twenty kilobytes, and the
    // memory of the chip does not have two of them: the connection of the
    // printer and the connection of the questions cannot be open at the same
    // time. The connection of the printer is there for hours, and the
    // questions are here for a moment: when the printer wants the room, the
    // connection of the questions is closed and made again when it is needed.
    xtouch_internet_close();

    // The address and the serial of the printer are read here, and not once
    // at the start of the device.
    //
    // The user can change them from the page of the setup while the device
    // is running, and every try has to use the settings that are in the
    // device now: a try with the address of the old printer is a try at a
    // printer that is not there any more.
    //
    // The room of the connection belongs to this task here, so the address
    // and the topics are written while nobody else is reading them.
    xtouch_pubSubClient.setServer(xtouch_mqtt_printer_host(), 8883);
    xtouch_mqtt_topic_setup();

    xtouch_heap_trace("the printer is asked for");

    // The certificate of the user is put on the connection now.
    //
    // The certificate of the user is the one of his own BambuBuddy: the
    // printer proves who it is with a certificate of Bambu, and a printer
    // that BambuBuddy fronts proves who it is with a certificate of that
    // BambuBuddy.
    //
    // The certificate is put on the connection here and not once at the
    // start: the connection of the device is shared with the questions to
    // the internet, and those questions leave the connection in the state of
    // their own.
    //
    // The device does not take every certificate for the right one: it talks
    // to the printer only with a certificate it can check.
    // The device talks to the printer only when it can check the certificate
    // of the printer: see the rule in certificate_policy.hpp. A printer whose
    // certificate the device cannot check is a printer the device does not
    // talk to, and the user is told why.
    if (!xtouch_certificate_present())
    {
        // There is no certificate to check the printer with.
        //
        // The device says it and goes on: the printer is away, the page of
        // the setup is still there, and the user can give the certificate
        // that the printer has.
        ConsoleError.println(F("[XTouch][MQTT] The device has no certificate for the printer; "
                               "it does not talk to a printer whose certificate it cannot check"));

        xtouch_mqtt_connect_give();

        return false;
    }

    xtouch_certificate_apply(xtouch_wiFiClientSecure, XTOUCH_CERTIFICATE_PRINTER);

    // The certificate of a printer has the serial of the printer in it and
    // not the address of the network. The name that the certificate must
    // have is given to the connection here, so that a certificate that the
    // user gave to the device is not refused for an address that is not in
    // it.
    xtouch_wiFiClientSecure.setVerifyName(xTouchConfig.xTouchSerialNumber);

    // The way to the printer may not take half a minute.
    //
    // The library of the MQTT connects without a time of its own, so the
    // device would wait thirty seconds every time the printer is not there.
    // The time is given to the socket here, where the socket is open. The
    // core of the chip complains in its log when it is given to a socket
    // that is not there yet.
    //
    // The time is given **before** the question, and not after it: the core of
    // the chip keeps the time of the socket in the room of the connection,
    // and the room is made again by the question. A time that is given after
    // the question is a time that the next question will find.
    //
    // Ten seconds is long enough for a network that is weak or busy: the
    // reports of the printer are big, and a radio that is far from the
    // access point needs seconds for them. A printer that is not there is
    // found out in the background anyway, and the wait is made in the
    // background as well.
    xtouch_wiFiClientSecure.setTimeout(10);

    bool connected = xtouch_pubSubClient.connect(clientId.c_str(), "bblp", xTouchConfig.xTouchAccessCode);

    // The connection was made with the certificate of the user.
    //
    // The flag says what the connection really was: a connection that was
    // made without the certificate of the user is not a connection that took
    // it, and the page of the setup must not say that it did.
    bool withCertificate = !xtouch_wiFiClientSecure.certificateRefused();

    // A clock that does not know the time of the day refuses every
    // certificate of the world, and a refusal that is not a refusal must not
    // be remembered: the printer would then be said to have refused the
    // certificate of the user for the rest of the time that the device is on.
    //
    // A clock that is old is not a refusal either: a certificate that was
    // made after the clock of the chip is a certificate of the future for
    // it. Only a clock that the network or a server gave may say that a
    // certificate was refused.
    if (!connected && !withCertificate && xtouch_clock_is_trusted())
    {
        // The printer refused the certificate of the user.
        //
        // The certificate of the user is the one of his own BambuBuddy, and the
        // printer of Bambu proves who it is with a certificate of Bambu. A
        // printer that does not take the certificate of the user is a printer
        // whose certificate the device cannot check, and the device does not
        // talk to a printer whose certificate it cannot check: see the rule
        // in certificate_policy.hpp.
        //
        // The device says it and goes on: the printer is away, the page of
        // the setup is still there, and the user can give the certificate
        // that the printer has.
        xtouch_certificate_set_refused(XTOUCH_CERTIFICATE_PRINTER, XTOUCH_CERTIFICATE_SLOT_USER,
                                       true);

#if XTOUCH_UNCHECKED_TLS_IS_ALLOWED
        // The way of the test bench: the connection is made without checking
        // the certificate, so that a bench without certificates can talk to a
        // thing. The firmware that ships does not come here.
        ConsoleError.println(F("[XTouch][MQTT] The printer did not take the certificate; "
                               "the connection is made without checking it"));

        xtouch_wiFiClientSecure.setInsecure();

        connected = xtouch_pubSubClient.connect(clientId.c_str(), "bblp", xTouchConfig.xTouchAccessCode);

        withCertificate = false;
#else
        ConsoleError.println(F("[XTouch][MQTT] The printer did not take the certificate; "
                               "the device does not talk to it without a certificate it trusts"));
#endif
    }

    if (connected)
    {
        ConsoleInfo.println(F("[XTouch][MQTT] ---- CONNECTED ----"));

        // What the room of the chip did during the handshake of the printer.
        //
        // The connection of the printer is made again when the printer or the
        // network goes away, and the memory of the chip is in bits by then:
        // the room of the chip is what keeps the handshake of the printer
        // alive.
        xtouch_tls_room_report("the printer");

        // The device is talking to the printer. The page of the setup says
        // so, and it says the opposite when the printer says no.
        xtouchMqttTalking = true;
        xtouchMqttAnswer = 0;
        xtouchMqttPrinterHost = xtouch_mqtt_printer_host();

        // The printer took the certificate of the user: the page of the setup
        // says so. A connection that was made without the certificate says
        // the opposite, and the user has to know it.
        if (xtouch_certificate_present())
        {
            xtouch_certificate_set_taken(XTOUCH_CERTIFICATE_PRINTER,
                                         XTOUCH_CERTIFICATE_SLOT_USER, withCertificate);
            xtouch_certificate_set_refused(XTOUCH_CERTIFICATE_PRINTER,
                                           XTOUCH_CERTIFICATE_SLOT_USER, !withCertificate);
        }

        // The time of the socket was given before the question, and not here.
        //
        // The core of the chip keeps the time of the socket in the room of the
        // connection, and the room is made again by every question: a time
        // that is given after the question is a time that the next question
        // will not find.

        // With an external status source the printer connection only
        // carries commands, so the report topic is left alone.
        if (!xtouch_datasource_is_external())
        {
            bool subscribed = xtouch_pubSubClient.subscribe(xtouch_mqtt_report_topic.c_str());
#ifdef XTOUCH_MQTT_TRACE
            ConsoleError.printf("[TRACE] subscribe(%s) = %d\n", xtouch_mqtt_report_topic.c_str(),
                                (int)subscribed);
#endif
        }

        xtouch_device_pushall();
        xtouch_device_get_version();

        // The filament commands that the page of the setup kept go out now:
        // the printer is reached, and the page said that they would be sent.
        //
        // The try holds the lock of the room of the chip and the lock of the
        // connection, and the sending takes the lock of the connection again:
        // it is a recursive lock of the same task, so it does not wait for
        // itself.
        xtouch_device_flush_pending_filaments();

        xtouch_mqtt_lastPushStatus = millis();
        xtouch_mqtt_connectedAt = millis();
        xtouch_mqtt_pushesThisConnection = 0;

        // The device has made the connection with the printer at least once:
        // the watch of the deaf link (main.cpp) knows there is a printer to
        // be deaf from. The time of the last real report is NOT given here:
        // a connection that is made and then hears nothing is the deafness
        // the watch looks for, and a moment given at the connection would
        // hide it.
        xtouch_mqtt_heardThePrinter = true;

        // The screen comes up in the task of the user interface.
        xtouch_mqtt_failStreak = 0;
        xtouch_mqtt_ready = true;
        xtouch_mqtt_away = false;

        xtouch_mqtt_connect_give();

        return true;
    }

    ConsoleError.printf("[XTouch][MQTT] ---- CONNECTION FAIL ----: %d\n", xtouch_pubSubClient.state());

    // The try failed: the streak of the failures grows, and the watch of the
    // deaf link mends the road sooner when the streak is long.
    xtouch_mqtt_failStreak++;

    // The printer said no, and the page of the setup must say the same. The
    // number of the answer is kept: the user has to know whether the code
    // is wrong or whether another program is talking to the printer.
    xtouchMqttTalking = false;
    xtouchMqttAnswer = xtouch_pubSubClient.state();
    xtouchMqttPrinterHost = xtouch_mqtt_printer_host();

    // The room of the handshake is given back.
    //
    // The try that fails keeps the buffers of the handshake in the memory of
    // the chip: thirty-two kilobytes that the page of the setup and the rest
    // of the device cannot do without. The printer is not there, so its room
    // is of no use to it.
    xtouch_wiFiClientSecure.stop();
    xtouch_bufferedClient.flush();
    xtouch_mqtt_throw_the_message_away();

    xtouch_mqtt_away = true;

    switch (xtouch_pubSubClient.state())
    {

    case -4: // MQTT_CONNECTION_TIMEOUT
    case -2: // MQTT_CONNECT_FAILED
    case -3: // MQTT_CONNECTION_LOST
    case -1: // MQTT_DISCONNECTED
        // The printer is not there. The device waits and tries again: it
        // does not restart itself, because the page of the setup would go
        // away with it.
        break;

    case 1: // MQTT BAD_PROTOCOL
    case 2: // MQTT BAD_CLIENT_ID
    case 3: // MQTT UNAVAILABLE
    case 4: // MQTT BAD_CREDENTIALS
    case 5: // MQTT UNAUTHORIZED
        // The printer says no. A restart does not make it say yes, and the
        // user has to be able to reach the page of the setup to give the
        // right code.
        xtouch_mqtt_wrongCode = true;
        break;
    };

    xtouch_mqtt_connect_give();

    return false;
}

// The task that makes the tries at the printer.
//
// The task waits for the ask of the task of the user interface and makes
// the try when it comes. The screen is drawn all the time: a printer that
// is away must not stop the device from being a device.
static void xtouch_mqtt_connect_task(void *parameter)
{
    bool firstTry = true;

    while (true)
    {
        while (!xtouch_mqtt_connectWanted)
        {
            vTaskDelay(20 / portTICK_PERIOD_MS);
        }

        xtouch_mqtt_connectWanted = false;
        xtouch_mqtt_connecting = true;

        // The time of the try: on the one core of the chip, the handshake of
        // TLS is time the screen does not have. The slow tries are said out
        // loud, so a slow screen can be told apart from a slow printer.
        uint32_t tryStart = millis();

        xtouch_mqtt_connect();

        uint32_t tryTook = millis() - tryStart;

        if (tryTook > 1000)
        {
            Serial.printf("[XTouch][MQTT] the try took %u ms\n", (unsigned)tryTook);
        }

        xtouch_mqtt_connecting = false;

#ifdef XTOUCH_MQTT_TRACE
        // How much of the stack of the task was left after the try.
        //
        // The try at the printer makes the handshake of TLS, and the
        // handshake of TLS is the deepest thing this task does. The number
        // says whether the stack is big enough; a number of zero means it
        // was not.
        xtouch_heap_trace("after the try at the printer");
        ConsoleError.printf("[TRACE] the stack of the task of the printer: %u bytes free\n",
                            (unsigned)uxTaskGetStackHighWaterMark(xtouch_mqtt_connectTask));
#endif

        // The page of the setup waits for this before it looks for the
        // networks around the device: the look takes a piece of the memory
        // of the chip, and the connection of the printer wants that piece
        // more than the look does.
        if (firstTry)
        {
            firstTry = false;

            xtouch_provision_printer_tried();
        }

        // The task waits for the next ask.
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

// The task that makes the tries at the printer.
//
// The task waits for the ask of the task of the user interface and makes
// the try when it comes. The screen is drawn all the time: a printer that
// is away must not stop the device from being a device.
//
// The stack of the task is eight kilobytes in one piece, and the task is
// made here — in the setup of the MQTT, after the network of the user is up
// — and nowhere else. It was tried earlier, in the prepare of the MQTT,
// while the memory of the chip is still in one piece: the task was then
// made before the radio, and **the radio then refused to start** — every
// boot of the device died at "begin(): set config failed!" from
// WiFiSTA.cpp, fell back to its own network and stopped (four boots
// measured, and the boots without the early task all connected). Why the
// task of the try standing before the radio breaks the start of the radio
// was not found; the measurement is the law: **no task is made before the
// radio.**
//
// The stack must then fit in the memory of the chip that is left after the
// radio is up. It does, because the rooms of the message are taken at the
// prepare of the MQTT and are sized so that the piece left at the setup of
// the MQTT holds the stack (the measure of the chip: about 15 kilobytes in
// one piece with the rooms of sixteen and twelve kilobytes).
//
// Eight kilobytes are enough: the task does the handshake of the printer and
// nothing else, and the handshake of a printer that is watched over the
// network of the user was made with four kilobytes in the firmware of
// before.
//
// The function does nothing when the task is there.
void xtouch_mqtt_task_start()
{
    if (xtouch_mqtt_connectTask != NULL)
    {
        return;
    }

    xtouch_heap_trace("before the task of the printer");

    // The task of the try stands below the task of the screen: the handshake
    // of TLS is seconds of the one core of the chip, and the screen must
    // answer the finger while the handshake is made. The try waits for the
    // screen, and not the other way about.
    if (xTaskCreate(xtouch_mqtt_connect_task, "mqtt_connect", 8192, NULL, 0, &xtouch_mqtt_connectTask) != pdPASS)
    {
        ConsoleError.println(F("[XTouch][MQTT] The task of the try at the printer could not be made"));
        xtouch_mqtt_connectTask = NULL;
    }
}

void xtouch_mqtt_setup()
{
    lv_label_set_text(introScreenCaption, LV_SYMBOL_CHARGE " Connecting Printer");
    lv_timer_handler();
    lv_task_handler();
    delay(32);

    xtouch_mqtt_topic_setup();

    // The lock of the connection knows how to put the connection on hold.
    //
    // A question to the internet wants the room of the connection of the
    // printer, and the two of them do not fit in the memory of the chip at
    // the same time. The question puts the connection on hold while it is
    // made, and the connection is made again after the question.
    xtouch_client_lock_set_printer_hold(xtouch_mqtt_printer_hold,
                                        xtouch_mqtt_printer_resume);

    xtouch_wiFiClientSecure.flush();
    xtouch_wiFiClientSecure.stop();

    // The pieces that are kept are thrown away with the connection.
    //
    // A piece of a message that was half read is not a message, and the
    // device must not read it as the beginning of the next one.
    xtouch_bufferedClient.flush();
    xtouch_mqtt_throw_the_message_away();

    // The try at the printer does not wait long.
    //
    // A printer that is switched off must not hold the device up: the
    // screen has to keep running and the page of the setup has to stay
    // reachable. The handshake of TLS is made in the background, so a long
    // wait only delays the next try.
    //
    // Five seconds is enough for a printer that is on the network of the
    // user: the certificate of the printer has to come over the network in
    // one piece, and the printer and the device may be far from the access
    // point. A printer that does not answer in five seconds is not there,
    // and the room of the chip is wanted by the page of the setup.
    xtouch_wiFiClientSecure.setHandshakeTimeout(5);
    // The TCP connect waits five seconds, and not ten: the measure of the
    // device says a connect that is answered comes in under a second, and a
    // connect that is not answered (the road is closed) wastes ten seconds
    // of the device and of the watch before the failure is told. Five
    // seconds halves the wasted time, and the handshake has its own time
    // above (it is the bridge that is slow there, not the road).
    xtouch_pubSubClient.setSocketTimeout(5);

    // The broker is NOT asked to cut its records in smaller pieces.
    //
    // The ask was made because the report of a printer is one piece of about
    // nine and a half kilobytes and the room of the chip for one piece of TLS
    // was five. The broker does not cut the report: it CUTS THE REPORT. It
    // writes the report in one record and keeps only 2 048 bytes of it, and
    // the rest of the report never comes. The reader of MQTT then waits for
    // the rest of the report for ten seconds on every message, the screen of
    // the device is frozen for those ten seconds, and the state of the
    // printer is never read: the message comes short and the reader says
    // "IncompleteInput (2014 bytes)".
    //
    // The room of the connection of the chip now holds the whole report (see
    // include/mbedtls/esp_config.h), so the broker is left alone and sends
    // the report whole.
    xtouch_wiFiClientSecure.setSmallPieces(false);

    // The connection is named in the log of the device: when a record of TLS
    // is refused, the log says that it was the connection with the printer.
    xtouch_wiFiClientSecure.setRoomName("printer");

    xtouch_pubSubClient.setServer(xtouch_mqtt_printer_host(), 8883);

    // The room of the buffer holds the whole of the report of the printer.
    //
    // The report is thirteen thousand seven hundred bytes and more. The room
    // of two kilobytes made the library write every byte of the report into
    // a stream, one at a time, and the stream took two hundred and fourteen
    // milliseconds a report (the measure of the device) while the screen of
    // the device waited for every byte of it. The room of fifteen kilobytes
    // holds the report whole, the callback reads it where it stands, and the
    // byte-at-a-time stream is gone.
    //
    // A message bigger than the room is thrown away by the library (a report
    // of three AMS units would need a bigger room), and the failure of the
    // room is said out loud.
    if (!xtouch_pubSubClient.setBufferSize(15360))
    {
        ConsoleError.println(F("[XTouch][MQTT] The room of the buffer could not be made; "
                               "the reports of the printer will be thrown away"));
    }
    // The ping of the library waits sixty seconds, and not ten.
    //
    // The measure of the device: every connection died at twenty seconds by
    // the hand of the library itself — the ping at ten seconds got no answer
    // (the radio of the device hears nothing of the answer, or the ping does
    // not come through), and the library cut the connection at the second
    // ping. That cut gives the connection away without the word of goodbye
    // (MQTT DISCONNECT), and the bridge of the printer is left with a session
    // that is a zombie: the reports of the printer come no more to the
    // connections that follow.
    //
    // The watch of the quietness (thirty seconds) is the one that must cut a
    // connection that is deaf, and it cuts it with the word of goodbye. The
    // ping at sixty seconds is then a ping of the library that only matters
    // when the printer speaks every second and the watch never cuts.
    //
    // The bridge takes the sixty: the measure of the computer against the
    // bridge says the bridge does not cut a client that asks for sixty (the
    // observer of tools/host ran a hundred and twenty seconds on sixty, and
    // the bridge answered its ping in a millisecond).
    xtouch_pubSubClient.setKeepAlive(60);

    // The task of the try is made here, and this is the only place it is
    // made. The stack of eight kilobytes must fit in the memory of the chip
    // that is left after the radio is up, and the rooms of the message (taken
    // at the prepare of the MQTT) are sized so that it does fit. The task is
    // never made before the radio: a task that stands before the radio breaks
    // the start of the radio (measured: "begin(): set config failed!" at
    // every boot, and the device stopped in a loop).
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        // The printer is reached through the API of BambuBuddy: the status
        // comes from there and the commands go there as well.
        //
        // The connection with the printer is not made. The memory of the
        // chip holds the page of the setup and one secure connection, and the
        // secure connection of the printer and the secure connection of the
        // API do not fit in the room that is left: the one that comes second
        // is told that there is no room for it, and the questions to the
        // internet fail.
        ConsoleInfo.println(F("[XTouch][MQTT] The printer is reached through the API of BambuBuddy"));

        xtouch_provision_printer_tried();
    }
    else if (xtouch_mqtt_printer_ready())
    {
        // The room of the message of the printer is taken here, and not
        // before: a device that watches the printer through the API of
        // BambuBuddy never reads a message of the printer over MQTT, and the
        // room of it is twenty-two kilobytes that the API needs more.
        //
        // The room of the message and the room of the reader are given to the
        // client of MQTT here, so a message that comes is written in the
        // buffer and read by the reader.
        if (xtouch_mqtt_take_the_room())
        {
            // The stream is not given to the library: the room of the buffer
            // holds the whole of the report now (see the setup of the
            // client), and the callback reads the message where the library
            // hands it over. The stream of bytes, one at a time, took two
            // hundred and fourteen milliseconds a report — the measure of
            // the device — and the screen waited for every byte of it.
            xtouch_pubSubClient.setCallback(xtouch_pubSubClient_streamCallback);

            xtouch_mqtt_task_start();
        }
        else
        {
            xtouch_provision_printer_tried();
        }
    }
    else
    {
        // There is no printer to try at. The page of the setup does not have
        // to wait for a try that will not come.
        xtouch_provision_printer_tried();
    }

    /* home */
    lv_msg_subscribe(XTOUCH_COMMAND_LIGHT_TOGGLE, xtouch_device_onLightToggleCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_LIGHT_SET, xtouch_device_onLightSetCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_STOP, xtouch_device_onStopCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_PAUSE, xtouch_device_onPauseCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_RESUME, xtouch_device_onResumeCommand, NULL);

    /* control */
    lv_msg_subscribe(XTOUCH_COMMAND_HOME, xtouch_device_onHomeCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_LEFT, xtouch_device_onLeftCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_RIGHT, xtouch_device_onRightCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_UP, xtouch_device_onUpCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_DOWN, xtouch_device_onDownCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_BED_TARGET_TEMP, xtouch_device_onBedTargetTempCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_NOZZLE_TARGET_TEMP, xtouch_device_onNozzleTargetCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_PART_FAN_SPEED, xtouch_device_onPartSpeedCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_AUX_FAN_SPEED, xtouch_device_onAuxSpeedCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_CHAMBER_FAN_SPEED, xtouch_device_onChamberSpeedCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_PRINT_SPEED, xtouch_device_onPrintSpeedCommand, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_UNLOAD_FILAMENT, xtouch_device_onUnloadFilament, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_LOAD_FILAMENT, xtouch_device_onLoadFilament, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_AMS_CONTROL, xtouch_device_command_ams_control, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_AMS_SET_FILAMENT, xtouch_device_command_ams_set_filament, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_AMS_LOAD_SLOT, xtouch_device_command_ams_load_slot, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_SKIP_OBJECTS, xtouch_device_command_skip_objects, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_CLEAN_PRINT_ERROR, xtouch_device_command_clean_print_error, NULL);

    /* filament */
    lv_msg_subscribe(XTOUCH_COMMAND_EXTRUDE_UP, xtouch_device_onNozzleUp, NULL);
    lv_msg_subscribe(XTOUCH_COMMAND_EXTRUDE_DOWN, xtouch_device_onNozzleDown, NULL);

    delay(2000);

    xtouch_mqtt_configured = true;
}

// Gives the connection with the printer the settings that were just stored.
//
// The address of the printer, the serial of the printer and the code of the
// printer may all have changed. The connection that is there is a connection
// to the old printer, so it is dropped and made again with the new ones.
//
// The device does not start itself again for this: the browser that stored
// the settings is still there, and a device that starts itself again takes
// the answer of the page away with it.
static void xtouch_mqtt_apply_settings(void)
{
    // The connection that is there is a connection to the old printer, so it
    // is dropped.
    //
    // The lock is not waited for: the task of the try may be in the middle of
    // a handshake, and the screen must go on being drawn. The try that is
    // asked for below reads the address and the serial of the printer from
    // the device, so it uses the new ones even when this connection could
    // not be dropped here.
    if (xtouch_mqtt_client_try())
    {
        // The connection of the MQTT closes the connection of the chip when
        // it goes away: the client of the MQTT is the one that holds it.
        xtouch_pubSubClient.disconnect();
        xtouch_bufferedClient.flush();
        xtouch_mqtt_throw_the_message_away();

        xtouch_mqtt_client_give();
    }

    // The device is not talking to the printer until the next try says so.
    xtouchMqttTalking = false;
    xtouchMqttPrinterHost = xtouch_mqtt_printer_host();

    // The room of the message of the printer is taken when the MQTT of the
    // printer is really used.
    //
    // The device may have been watching the printer through the API of
    // BambuBuddy, which does not read a message of the printer over MQTT, and
    // is now set up to watch the printer itself. The room is taken at that
    // moment, and the client of MQTT is given the buffer of the message.
    if (!xtouch_datasource_uses_bambuddy_rest())
    {
        if (xtouch_mqtt_take_the_room())
        {
            // The stream is not given to the library: the room of the buffer
            // holds the whole of the report (see the setup of the client),
            // and the callback reads the message where the library hands it
            // over — not one byte at a time.
            xtouch_pubSubClient.setCallback(xtouch_pubSubClient_streamCallback);
        }
    }

    // The try is asked for at once.
    xtouch_mqtt_nextTry = 0;
    xtouch_mqtt_connectWanted = true;
}

void xtouch_mqtt_loop()
{
    // The number of times the device has been here.
    //
    // The number says whether the device is working while the connection of
    // the printer is being made: the handshake of TLS takes seconds, and the
    // screen has to go on being drawn all that time.
    static volatile uint32_t xtouch_mqtt_beats = 0;

    xtouch_mqtt_beats++;

    if (!xtouch_mqtt_configured)
    {
        // There is no network yet, so there is nothing to connect to.
        return;
    }

    // The printer answered.
    //
    // The device comes up here, in the task of the user interface, because
    // the screen belongs to this task. The task of the try only says that
    // the printer is there.
    if (xtouch_mqtt_ready)
    {
        xtouch_mqtt_ready = false;
        xtouch_mqtt_awayTold = false;
        xtouch_mqtt_onMqttReady();
    }
    // The printer is away.
    //
    // The screen says so, so the user knows that the commands cannot go out
    // and that the light of the chamber is not going to change.
    if (xtouch_mqtt_away && !xtouch_mqtt_awayTold)
    {
        xtouch_mqtt_awayTold = true;

        XTOUCH_MESSAGE_DATA eventData;
        eventData.data = 0;
        lv_msg_send(XTOUCH_ON_PRINTER_AWAY, &eventData);
    }

    // The printer said no.
    //
    // The code of the user is wrong. The device asks again and again, and
    // the user has to reach the page of the setup to give the right code, so
    // the screen says what is wrong.
    if (xtouch_mqtt_wrongCode)
    {
        xtouch_mqtt_wrongCode = false;

        if (introScreenIsAlive())
        {
            introCaptionSet(LV_SYMBOL_WARNING " MQTT ERROR");
        }
    }

#ifdef XTOUCH_MQTT_TRACE
    // The memory of the chip while the device is working.
    //
    // The trace is made here, before the try at the printer is looked at,
    // so the numbers are there while the handshake of TLS is running: the
    // handshake is the deepest thing the device does, and it is the thing
    // that needs the memory of the chip in one piece.
    {
        static uint32_t lastHeapTrace = 0;

        if ((int32_t)(millis() - lastHeapTrace) > 300)
        {
            lastHeapTrace = millis();

            ConsoleError.printf("[TRACE] the memory of the chip: %d bytes free, %d in one piece, connecting=%d, beats=%u\n",
                                (int)ESP.getFreeHeap(),
                                (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
                                (int)xtouch_mqtt_connecting,
                                (unsigned)xtouch_mqtt_beats);
        }
    }
#endif

    if (xtouch_mqtt_connecting)
    {
        // The task of the try is at the printer. The device does not wait for
        // it: the screen goes on being drawn and the touch goes on answering.
        return;
    }

    if (xtouch_datasource_uses_bambuddy_rest())
    {
        // The printer is reached through the API of BambuBuddy, so there is
        // no connection to make and nothing to read here. The status comes
        // from the task of BambuBuddy, and the commands go out through the
        // same API.
        return;
    }

    // The connection belongs to one task at a time.
    //
    // The task of the try may be in the middle of the handshake right now,
    // and the handshake and the reading of a message both work on the same
    // pieces of memory. So the task of the user interface only reads when
    // the connection is its own.
    if (!xtouch_mqtt_client_try())
    {
        return;
    }

    // The time of the reading: the library reads the socket and the callback
    // reads the message, and both stand in the task of the screen. The slow
    // readings are said out loud, so the hunt of a slow screen knows whether
    // the printer or the screen is the slow one.
    uint32_t readingStart = millis();

    xtouch_pubSubClient.loop();

    uint32_t readingTook = millis() - readingStart;

    if (readingTook > 200)
    {
        Serial.printf("[XTouch][MQTT] the reading of the printer took %u ms\n",
                      (unsigned)readingTook);
    }

    // A message that was not read whole is thrown away.
    //
    // The library of the MQTT gives up on a message whose pieces do not come,
    // and it says nothing about it. The bytes that came stay in the room of
    // the message, and the next message is read on top of them: the device
    // would read a state that is not the state of the printer, and it would
    // show it on the screen.
    if (xtouch_bufferedClient.readGaveUp())
    {
        xtouch_bufferedClient.clearReadGaveUp();

        xtouch_mqtt_throw_the_message_away();
    }

    // The printer is quiet: the connection is broken even though the library
    // of the chip says that it is open.
    //
    // The watch was in the reading of the messages, and a message that never
    // comes is never read: the connection could stay open for ever with
    // nothing behind it, and the device would show the state of the printer
    // as it was the last time it heard of it. The filament that was changed
    // at the printer would never be seen.
    //
    // The watch is here instead, where the device looks at the connection
    // anyway: a printer that says nothing for thirty seconds is a printer
    // that is not there, and the connection is made again.
    // The watch of the quietness watches a connection that is made. The
    // measure of the device said the watch fired at the start of the device
    // (the last report is the zero of the clock), asked a question of a
    // socket that was not there, and said the road was closed when the road
    // was never opened.
    // The two measures of the watch: a connection that has read a report and
    // then heard nothing is a road that died in service, and ten seconds name
    // it; a connection that has not read its first report yet is given the
    // longer thirty, for the first report is late more often than the measure
    // of the ten seconds allowed.
    uint32_t quietTimeoutSeconds = (xtouch_mqtt_pushesThisConnection > 0)
                                       ? XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT
                                       : XTOUCH_MQTT_FIRST_REPORT_TIMEOUT;

    if (xtouch_pubSubClient.connected()
        && (millis() - xtouch_mqtt_lastPushStatus) > ((unsigned long)quietTimeoutSeconds * 1000))
    {
#ifdef XTOUCH_PROVISION_TRACE
        ConsoleError.printf("[TRACE] the printer is quiet: the last status is %u ms old, "
                            "the stream holds %u bytes\n",
                            (unsigned)(millis() - xtouch_mqtt_lastPushStatus),
                            (unsigned)(xtouchMqttStream != NULL ? xtouchMqttStream->current_length() : 0));
#endif
        // A printer that is on hold for a question to the internet or for the
        // page of the setup is not a quiet printer: the connection is closed
        // on purpose, and the watch must not close it again.
        if (!xtouch_mqtt_quietBroken && !xtouchMqttOnHold)
        {
            xtouch_mqtt_quietBroken = true;

            // The question before the cut: the device sends a ping of its own
            // and waits a moment for the answer. The answer says whether the
            // road was open when the reports stopped coming: a ping that is
            // answered is a bridge that stopped the reports while the road
            // goes on; a ping that is not answered is a road that stopped the
            // bytes. The two are different faults and they need different
            // hands to mend them.
            uint8_t ping[2] = {0xC0, 0x00};
            xtouch_wiFiClientSecure.write(ping, 2);

            // One second is enough: the bridge answers the ping in a
            // millisecond when it is there, and the wait is a wait of the
            // task of the screen — it is kept short on purpose.
            uint32_t waitUntil = millis() + 1000;
            bool answered = false;

            while ((int32_t)(millis() - waitUntil) < 0)
            {
                if (xtouch_wiFiClientSecure.available() > 0)
                {
                    answered = true;
                    break;
                }
                delay(25);
            }

            Serial.printf("[XTouch][MQTT] The printer is quiet: the connection is made again; "
                          "the ping of the question was answered: %s\n",
                          answered ? "yes — the road is open and the reports stopped"
                                   : "no — the road is closed");

            // The state of the device at the death of the connection: how much
            // service the connection gave, and the memory and the radio as
            // they stand at the moment the road is named closed. The hunt of
            // the dead road reads this: a death with a whole memory and a
            // strong signal is the radio of the chip, and a death with a
            // starved memory is the room of the chip.
            Serial.printf("[XTouch][MQTT] the death of the connection: %u reports were read "
                          "on it over %u s; the chip has %d bytes free, %d in one piece; "
                          "%u pieces starved; the signal is %d\n",
                          (unsigned)xtouch_mqtt_pushesThisConnection,
                          (unsigned)((millis() - xtouch_mqtt_connectedAt) / 1000),
                          (int)ESP.getFreeHeap(),
                          (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL),
                          (unsigned)xtouch_net_room_starved(),
                          (int)WiFi.RSSI());

            // The connection is cut with the word of goodbye (MQTT DISCONNECT
            // goes out in disconnect()), and the road is left alone: the
            // measure of the device says the radio that is given up without
            // the TCP goodbye leaves the bridge with a socket that is still
            // open, and the connections that come after are not served. The
            // road that is closed is mended by the watch of the deaf link
            // (main.cpp), which asks for the network again in its own time.
            xtouch_pubSubClient.disconnect();
        }
    }
    else
    {
        // The printer is talking again: the watch is ready for the next time.
        xtouch_mqtt_quietBroken = false;
    }

#ifdef XTOUCH_MQTT_TRACE
    {
        static uint32_t lastTrace = 0;
        if ((int32_t)(millis() - lastTrace) > 2000)
        {
            lastTrace = millis();
            ConsoleError.printf("[TRACE] mqtt connected=%d available=%d streamLen=%u topic=%s\n",
                                (int)xtouch_pubSubClient.connected(),
                                (int)xtouch_wiFiClientSecure.available(),
                                (unsigned)(xtouchMqttStream != NULL ? xtouchMqttStream->current_length() : 0),
                                xtouch_mqtt_report_topic.c_str());
        }
    }
#endif

#ifdef XTOUCH_NET_ROOM_TRACE
    // What the rooms of the chip are doing while the printer is quiet.
    //
    // The printer stops talking when the network of the chip cannot send the
    // answer that opens the window of the connection. The room of the network
    // is the place where the pieces of the network are kept, and its numbers
    // say whether it had room for them.
    {
        static uint32_t lastRoomTrace = 0;
        if ((int32_t)(millis() - lastRoomTrace) > 1000)
        {
            lastRoomTrace = millis();
            xtouch_net_room_report();
            xtouch_tls_room_report("the printer is quiet");
        }
    }
#endif

    if (!xtouch_pubSubClient.connected())
    {
        // The printer is away. The device waits a moment and tries again,
        // so the rest of the device keeps working in the meantime: the
        // screen, the page of the setup and the other sources of the
        // status.
        //
        // The connection that is on hold for a question to the internet is
        // not a failure: the device starts talking to the printer again as
        // soon as the question is done.
        if (!xtouchMqttOnHold)
        {
#ifdef XTOUCH_TLS_ROOM_TRACE
            xtouch_tls_room_say("the printer is away");
#endif

            xtouchMqttTalking = false;
        }

        uint32_t now = millis();

        if ((int32_t)(now - xtouch_mqtt_nextTry) < 0)
        {
            xtouch_mqtt_client_give();

            delay(10);
            return;
        }

        // The page of the setup is open with a browser.
        //
        // The connection of the printer wants two pieces of sixteen
        // kilobytes in one piece each, and the memory of the chip does not
        // have them while the page is open. The device waits for the
        // browser to go and tries again after that.
        if (xtouch_provision_serving())
        {
            xtouch_mqtt_client_give();

            delay(100);
            return;
        }

        xtouch_mqtt_nextTry = now + XTOUCH_MQTT_RETRY;

        // The device says what it is waiting for, before the wait starts.
        if (!xtouch_mqtt_firstConnectionDone)
        {
            // The printer is on the network of the user, and only the cloud
            // of Bambu is somewhere else: the text of the upstream firmware
            // was wrong for every printer that is watched over the network.
            if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBU_CLOUD)
            {
                introCaptionSet(LV_SYMBOL_CHARGE " Connecting to the Bambu Cloud");
            }
            else
            {
                introCaptionSet(LV_SYMBOL_CHARGE " Connecting to the printer");
            }
        }

        // The try is made in the background, so a printer that is not there
        // does not hold the device up.
        xtouch_mqtt_connectWanted = true;

        xtouch_mqtt_client_give();

        return;
    }

    xtouch_mqtt_client_give();

    delay(10);
}

#endif