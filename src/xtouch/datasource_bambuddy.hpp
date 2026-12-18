#ifndef _XLCD_DATASOURCE_BAMBUDDY
#define _XLCD_DATASOURCE_BAMBUDDY

// Bambuddy as a status source.
//
// Two transports are supported:
//
//   MQTT  the device subscribes to "<prefix>/printers/<serial>/status" on the
//         user's broker, where Bambuddy publishes the printer state
//   REST  the device polls "<bambuddy>/api/v1/printers/<id>/status"
//
// Both feed the same model as the printer's own push_status.

#include <Arduino.h>
#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <new>
#include "debug.h"
#include "datasource.h"
#include "ams_data.hpp"
#include "bambuddy_command.hpp"
#include "bambuddy_paths.hpp"
#include "certificate.h"
#include "client_lock.h"
#include "clock_of_day.h"
#include "command_result.h"
#include "datasource_filter.hpp"
#include "http.hpp"
#include "instance_pair.hpp"
#include "mqtt.h"
#include "mqtt_state.h"
#include "printer_id.h"
#include "print_state.hpp"
#include "provisioning.h"
#include "refusal_words.hpp"
#include "status_publish.h"
#include "types.h"
#include "datasource_cloud.hpp"

static PubSubClient xtouch_datasource_client;
static WiFiClient xtouch_datasource_network;

// The secure connection of the broker.
//
// The connection is made when it is needed and not before. The room of a
// secure connection is about five kilobytes, and the device has very little
// memory: the room of the whole heap that can hold a byte is about forty
// kilobytes, and the first task of the system takes a third of it before the
// device is even awake.
//
// A connection that is made before the system of the device starts takes
// the room that the first task of the system needs, and the device never
// comes up: it restarts again and again, and the screen says nothing. The
// connection is therefore made when the device is awake and the room is
// there, and the device says so when there is no room.
//
// The CLIENT of the connection is a different thing: it holds the room of the
// connection of TLS inside it, and that room is two thousand two hundred
// bytes in one piece. It is made when the connection is needed, and the
// memory of the chip is in pieces by then: the room comes from the room of
// the pieces of TLS when the memory of the chip cannot serve it (see
// room_allocator.cpp), and the question that asks for it is caught, so that
// the device says that there was no room instead of stopping itself.
static XtouchSecureClient *xtouch_datasource_secure = NULL;
static uint32_t xtouch_datasource_lastConnect = 0;
static int xtouch_datasource_printerId = 0;
static bool xtouch_datasource_printerIdKnown = false;
static bool xtouch_datasource_clientReady = false;

// The topic the status is read from. An explicit topic wins, because a Home
// Assistant feed has a layout of its own; otherwise the Bambuddy default
// "<prefix>/printers/<serial>/status" is used.
static inline String xtouch_datasource_topic(void)
{
    if (xTouchConfig.xTouchStatusTopic[0] != '\0')
    {
        return String(xTouchConfig.xTouchStatusTopic);
    }

    const char *prefix = xTouchConfig.xTouchTopicPrefix[0] != '\0' ? xTouchConfig.xTouchTopicPrefix : "bambuddy";
    return String(prefix) + "/printers/" + xTouchConfig.xTouchRemoteSerial + "/status";
}

// Maps the print state word Bambuddy uses onto the device's own states.
//
// The word is a free text in the answer of the instance, and the instance
// has been seen saying "FINISH" and "RUNNING" and "FAILED". A word that the
// device does not know is not a failure: the device shows the printer as
// idle, which is what a printer that is not printing looks like.
//
// The rule is in a file of its own, so it can be tried without a device.
static inline void xtouch_datasource_set_print_state(const char *state)
{
    switch (xtouch_print_state_from_word(state))
    {
    case XTOUCH_PRINT_STATE_RUNNING:
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;
        break;

    case XTOUCH_PRINT_STATE_PAUSED:
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_PAUSED;
        break;

    case XTOUCH_PRINT_STATE_PREPARE:
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_PREPARE;
        break;

    case XTOUCH_PRINT_STATE_FINISHED:
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_FINISHED;
        break;

    case XTOUCH_PRINT_STATE_FAILED:
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_FAILED;
        break;

    default:
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_IDLE;
        break;
    }
}

// Fills the model from a Bambuddy status payload. The payload carries the
// same field names the printer uses, with the AMS inventory at the root.
static inline void xtouch_datasource_parse_status(JsonVariant root)
{
    if (root.isNull())
    {
        return;
    }

    JsonVariant temperatures = root["temperatures"];

    bambuStatus.bed_temper = temperatures["bed"] | 0.0;
    bambuStatus.bed_target_temper = temperatures["bed_target"] | 0.0;
    bambuStatus.nozzle_temper = temperatures["nozzle"] | 0.0;
    bambuStatus.nozzle_target_temper = temperatures["nozzle_target"] | 0.0;

    if (temperatures.containsKey("chamber"))
    {
        bambuStatus.chamber_temper = temperatures["chamber"] | 0.0;
    }

    bambuStatus.wifi_signal = root["wifi_signal"] | 0;
    bambuStatus.chamberLed = root["chamber_light"] | false;
    bambuStatus.cooling_fan_speed = root["cooling_fan_speed"] | 0;
    bambuStatus.big_fan1_speed = root["big_fan1_speed"] | 0;
    bambuStatus.big_fan2_speed = root["big_fan2_speed"] | 0;
    bambuStatus.printing_speed_lvl = root["speed_level"] | 0;

    // The progress of the running job.
    bambuStatus.mc_print_percent = (int)(root["progress"] | 0.0);
    bambuStatus.current_layer = root["layer_num"] | 0;
    bambuStatus.total_layers = root["total_layers"] | 0;
    bambuStatus.mc_left_time = root["remaining_time"] | 0;

    xtouch_datasource_set_print_state(root["state"] | "");

    if (root.containsKey("tray_now"))
    {
        xtouch_ams_parse_tray_now_json(root["tray_now"]);
    }

    // The AMS inventory and the external spool.
    xtouch_ams_parse_status_payload(root);

    // Bambuddy does not report the AMS hardware switch or the AMS state, so
    // they are assumed to be the normal ones. Without them the load and
    // unload actions would stay disabled for the whole time.
    if (root.containsKey("hw_switch_state"))
    {
        bambuStatus.hw_switch_state = root["hw_switch_state"] | 0;
    }
    else
    {
        bambuStatus.hw_switch_state = 1;
    }

    if (!root.containsKey("ams_status"))
    {
        bambuStatus.ams_status_main = AMS_STATUS_MAIN_IDLE;
    }

    if (root.containsKey("printer_name"))
    {
        strncpy(bambuStatus.printer_type, root["printer_name"] | "", sizeof(bambuStatus.printer_type) - 1);
        bambuStatus.printer_type[sizeof(bambuStatus.printer_type) - 1] = '\0';
    }

    if (root.containsKey("model"))
    {
        strncpy(bambuStatus.subtask_name, root["model"] | "", sizeof(bambuStatus.subtask_name) - 1);
        bambuStatus.subtask_name[sizeof(bambuStatus.subtask_name) - 1] = '\0';
    }

    // The name of the file being printed.
    if (root.containsKey("current_print"))
    {
        strncpy(bambuStatus.gcode_file, root["current_print"] | "", sizeof(bambuStatus.gcode_file) - 1);
        bambuStatus.gcode_file[sizeof(bambuStatus.gcode_file) - 1] = '\0';
    }

    // The serial of the printer the status belongs to, so the device knows
    // which printer it is looking at.
    if (root.containsKey("printer_serial"))
    {
        strncpy(xTouchConfig.xTouchRemoteSerial, root["printer_serial"] | "", sizeof(xTouchConfig.xTouchRemoteSerial) - 1);
        xTouchConfig.xTouchRemoteSerial[sizeof(xTouchConfig.xTouchRemoteSerial) - 1] = '\0';
    }

    // The screen is told that the state of the printer has changed.
    //
    // The screen does not look at the model of the printer by itself: it
    // waits to be told. A source that fills the model and says nothing
    // leaves the screen showing the numbers it was built with, and the user
    // thinks the printer has stopped reporting.
    //
    // The word is left here and the screen is told by the task of the user,
    // which is the task that owns the framework of the screen.
    xtouch_status_changed();
}

// ---------------------------------------------------------------------------
// MQTT transport

static void xtouch_datasource_onMessage(char *topic, byte *payload, unsigned int length)
{
    (void)topic;

    // A status with a full AMS inventory is larger than the 2 KB the client
    // defaults to, so both the buffer and the document are sized for it.
    DynamicJsonDocument doc(6144);
    if (deserializeJson(doc, payload, length) != DeserializationError::Ok)
    {
        ConsoleError.println(F("[XTouch][Source] Status payload could not be read"));
        return;
    }

    xtouch_datasource_parse_status(doc.as<JsonVariant>());
}

// ---------------------------------------------------------------------------
// REST transport

// What the device wants to happen.
//
// The commands of the device are written in the language of the printer: the
// MQTT of Bambu. When the printer is reached through the API of BambuBuddy,
// the command is turned into an address of the API and is asked there.
//
// The answer of the instance takes twenty seconds and more, and the screen of
// the device must go on being drawn while it waits. The command is therefore
// left in a queue, and the task of BambuBuddy takes it when it is free.
struct XTouchDatasourceCommand
{
    // The command as the device writes it for the MQTT of the printer.
    char request[384];

    // The call that says what happened.
    //
    // The call is made in the task of BambuBuddy, so it may not touch the
    // screen: it may only leave the answer somewhere the panel can take it.
    void (*done)(bool wentOut);
};

// The queue of the commands that are waiting.
//
// The queue holds two commands: a third one waits for one of them, and the
// user is told that the device is busy.
static QueueHandle_t xtouch_datasource_commandQueue = NULL;

// The room of the queue.
#define XTOUCH_DATASOURCE_COMMAND_QUEUE 2

// Looks up the numeric printer id Bambuddy uses for the configured serial.
//
// The number is looked up in a place of its own, because the list of the
// objects of the plate needs it as well.
static bool xtouch_datasource_resolve_printer_id()
{
    int id = 0;

    if (!xtouch_printer_id(&id))
    {
        return false;
    }

    xtouch_datasource_printerId = id;
    xtouch_datasource_printerIdKnown = true;
    return true;
}

// The signature of the filaments that are in the slots.
//
// The status comes every ten seconds, and the screen must not be built
// again every ten seconds: only a change of a filament is worth a redraw.
// The signature says what is in the slots, so the screen is told when a
// filament is taken out and another one is put in.
static char xtouch_datasource_amsSignature[256] = "";

// Tells the screen that the filaments of the slots have changed.
//
// The user changes the filament on the printer, and the device has to show
// it: the bar of the slots and the editor of the filament are the two
// places where the filament of a slot is shown.
static void xtouch_datasource_tell_ams_changed(void)
{
    char signature[256] = "";
    size_t used = 0;

    for (int unitIndex = 0; unitIndex < XTOUCH_AMS_MAX_UNITS; unitIndex++)
    {
        XTouchAmsUnit *unit = &bambuStatus.ams_units[unitIndex];

        for (int trayIndex = 0; trayIndex < XTOUCH_AMS_MAX_TRAYS; trayIndex++)
        {
            XTouchAmsTray *tray = &unit->trays[trayIndex];

            int written = snprintf(signature + used, sizeof(signature) - used,
                                   "%d/%d/%s/%s/%d;",
                                   unit->id, tray->id,
                                   tray->tray_info_idx, tray->tray_color,
                                   tray->remain);

            if (written < 0 || (size_t)written >= sizeof(signature) - used)
            {
                break;
            }

            used += (size_t)written;
        }
    }

    if (strcmp(signature, xtouch_datasource_amsSignature) == 0)
    {
        return;
    }

    strncpy(xtouch_datasource_amsSignature, signature, sizeof(xtouch_datasource_amsSignature) - 1);
    xtouch_datasource_amsSignature[sizeof(xtouch_datasource_amsSignature) - 1] = '\0';

    xtouch_mqtt_sendMsg(XTOUCH_ON_AMS, 1);
}

// The name of the state of the printer, in words.
//
// The names are the ones of BambuBuddy, so the heartbeat of the source and
// the screen of the device speak the same language.
static inline const char *xtouch_datasource_state_name(void)
{
    switch (bambuStatus.print_status)
    {
    case XTOUCH_PRINT_STATUS_RUNNING:
        return "RUNNING";
    case XTOUCH_PRINT_STATUS_PAUSED:
        return "PAUSED";
    case XTOUCH_PRINT_STATUS_PREPARE:
        return "PREPARE";
    case XTOUCH_PRINT_STATUS_FINISHED:
        return "FINISHED";
    case XTOUCH_PRINT_STATUS_FAILED:
        return "FAILED";
    default:
        return "IDLE";
    }
}

// The room of the reader of the answer of the instance.
//
// The reader holds the answer of the instance and not the whole of it: the
// filter keeps the rest out. The room grows when a printer with many units
// of the AMS needs more of it, the same way the reader of the message of
// the printer grows.
#define XTOUCH_DATASOURCE_DOCUMENT_ROOM 4096

// The biggest room the reader is given.
//
// A printer with many units of the AMS has a big answer, and the reader has
// to be big enough for it. The room is not bigger than this: the memory of
// the chip has to hold the reader and the body of the answer and the
// connection of the question at the same time.
#define XTOUCH_DATASOURCE_DOCUMENT_MAX 8192

// The room the reader has learned to need.
//
// The number is kept between two questions, so a printer with many units of
// the AMS is read with a big room from the second question on.
static size_t xtouch_datasource_documentRoom = XTOUCH_DATASOURCE_DOCUMENT_ROOM;

// The filter of the answer and the reader of the answer.
//
// The two are made once and kept: the room of the chip is taken before the
// question is made and not after it.
//
// The handshake of TLS takes the memory of the chip in pieces: the
// certificate of the instance is made with a big key, and the memory that
// the handshake needs and gives back is a hole that the memory of the chip
// cannot fill again with a room of four kilobytes. A room that is asked for
// after the handshake is therefore not found at all, and the answer of the
// instance is thrown away every time.
static DynamicJsonDocument *xtouchDatasourceFilter = NULL;
static DynamicJsonDocument *xtouchDatasourceReader = NULL;

// Makes the room of the reader and of the filter.
//
// Returns false when the memory of the chip did not give the room.
static bool xtouch_datasource_prepare_reader(void)
{
    if (xtouchDatasourceFilter != NULL && xtouchDatasourceReader != NULL)
    {
        return true;
    }

    if (xtouchDatasourceFilter == NULL)
    {
        xtouchDatasourceFilter = new (std::nothrow) DynamicJsonDocument(XTOUCH_DATASOURCE_FILTER_ROOM);

        if (xtouchDatasourceFilter == NULL || xtouchDatasourceFilter->capacity() == 0)
        {
            ConsoleError.println(F("[XTouch][Source] There is no room for the filter of the answer"));

            delete xtouchDatasourceFilter;
            xtouchDatasourceFilter = NULL;

            return false;
        }

        xtouchDatasourceFilter->clear();

        if (xtouch_datasource_fill_filter(*xtouchDatasourceFilter))
        {
            ConsoleError.println(F("[XTouch][Source] The filter of the answer does not fit"));

            delete xtouchDatasourceFilter;
            xtouchDatasourceFilter = NULL;

            return false;
        }
    }

    if (xtouchDatasourceReader == NULL)
    {
        xtouchDatasourceReader = new (std::nothrow) DynamicJsonDocument(xtouch_datasource_documentRoom);

        if (xtouchDatasourceReader == NULL || xtouchDatasourceReader->capacity() == 0)
        {
            ConsoleError.printf("[XTouch][Source] The memory of the chip did not give the room of "
                                "the reader: %u bytes were wanted\n",
                                (unsigned)xtouch_datasource_documentRoom);

            delete xtouchDatasourceReader;
            xtouchDatasourceReader = NULL;

            return false;
        }
    }

    return true;
}

// Reads the answer of the instance and gives the state of the printer to
// the device.
//
// The answer of the instance is the whole of the state of the printer, and it
// does not fit in the room of the chip as it is: it is read through the
// filter, and only the fields the device uses are kept.
//
// The reader and the filter are made here and given back here.
//
// They are not kept for the next question, and that is the whole point: the
// handshake of the next question wants the biggest piece of the memory of
// the chip that it can have, and the certificate of the instance is a big one
// (four thousand and ninety-six bits of key). A reader that stays for ever
// takes that piece away from the handshake, and the answer of the instance
// stops coming altogether.
//
// Returns true when the state of the printer was read.
static bool xtouch_datasource_apply_status(const String &body)
{
    if (!xtouch_datasource_prepare_reader())
    {
        return false;
    }

    DynamicJsonDocument *reader = xtouchDatasourceReader;
    DynamicJsonDocument *filter = xtouchDatasourceFilter;

    bool read = false;
    bool tooBig = false;

    for (int attempt = 0; attempt < 3; attempt++)
    {
        DeserializationError error = deserializeJson(*reader, body,
                                                     DeserializationOption::Filter(*filter));

        if (!error)
        {
            read = true;
            break;
        }

        if (error != DeserializationError::NoMemory)
        {
            ConsoleError.printf("[XTouch][Source] The answer of BambuBuddy was not understood: %s\n",
                                error.c_str());
            break;
        }

        tooBig = true;

        // The printer has more units of the AMS than the room was made for.
        // The room is doubled and the answer is read again.
        if (xtouch_datasource_documentRoom >= XTOUCH_DATASOURCE_DOCUMENT_MAX)
        {
            break;
        }

        // The connection to the internet is closed before the room is made
        // bigger: the room of a secure connection is about twenty kilobytes,
        // and the memory of the chip has to give it back to be able to give
        // a big room for the answer.
        xtouch_internet_close();

        xtouch_datasource_documentRoom = xtouch_datasource_documentRoom * 2;

        delete xtouchDatasourceReader;
        xtouchDatasourceReader = NULL;

        if (!xtouch_datasource_prepare_reader())
        {
            reader = NULL;
            break;
        }

        reader = xtouchDatasourceReader;
    }

    if (read && reader != NULL)
    {
        JsonVariant answer = reader->as<JsonVariant>();

        // The REST answer carries the same field names the MQTT one does.
        xtouch_datasource_parse_status(answer);

        // The filament that was changed on the printer has to show up on the
        // screen of the device.
        xtouch_datasource_tell_ams_changed();

        const char *name = answer["name"] | "";
        if (name[0] != '\0')
        {
            strncpy(bambuStatus.printer_type, name, sizeof(bambuStatus.printer_type) - 1);
            bambuStatus.printer_type[sizeof(bambuStatus.printer_type) - 1] = '\0';
        }
    }
    else if (tooBig)
    {
        ConsoleError.println(F("[XTouch][Source] The answer of BambuBuddy did not fit in the room of the reader"));
    }

    return read;
}

// The heartbeat of the source.
//
// A device that says nothing is a device the user cannot tell from a broken
// one. The answer of the instance is written down once a minute, with the
// state of the printer and the temperature of the nozzle, so the user sees
// that the device is still talking to the instance and that the printer is
// still there.
//
// The count of the answers is kept in the function itself: the task of
// BambuBuddy is the only one that asks, and the count has to survive the
// sleep of ten seconds between two questions.
static void xtouch_datasource_poll_rest()
{
    static uint32_t heartbeat = 0;

    // The page of the setup comes first.
    //
    // The question wants the room of the chip, and the page of the setup
    // wants it too. The page is the way the user reaches the device, so the
    // question waits for it: the round is put off and made again ten seconds
    // later. The status of the printer is ten seconds late, and the page is
    // never late.
    if (xtouch_provision_serving())
    {
        return;
    }

    // The room of the reader is taken before the question is made.
    //
    // The handshake of TLS takes the memory of the chip in pieces, and a room
    // that is asked for after the handshake is not found: the answer of the
    // instance would be thrown away every time.
    if (!xtouch_datasource_prepare_reader())
    {
        return;
    }

    if (!xtouch_datasource_resolve_printer_id())
    {
        return;
    }

    // The address of the instance and its key are taken in one piece: the
    // settings are written while the device is running, and a reader that
    // took the two at two different moments could get the address of one
    // instance and the key of another one.
    char instanceUrl[XTOUCH_INSTANCE_URL_MAX];
    char instanceKey[XTOUCH_INSTANCE_KEY_MAX];

    xtouch_instance_pair_get(instanceUrl, sizeof(instanceUrl),
                             instanceKey, sizeof(instanceKey));

    String url = String(instanceUrl);
    while (url.endsWith("/"))
    {
        url.remove(url.length() - 1);
    }
    url += "/api/v1/printers/";
    url += String(xtouch_datasource_printerId);
    url += "/status";

    String &body = xtouch_internet_body();
    int status = 0;

    // The lock of the connection is held while the answer is read: the body of
    // the answer is in a room that every question shares, and another question
    // must not write into it while this one is being read.
    if (!xtouch_client_lock_wait_for(XTOUCH_HTTP_LOCK_WAIT))
    {
        return;
    }

    bool asked = xtouch_http_bambuddy_get(url.c_str(), instanceKey, body, status);
    bool read = asked && xtouch_datasource_apply_status(body);

    xtouch_client_lock_give();

    if (!asked)
    {
        ConsoleError.printf("[XTouch][Source] BambuBuddy did not answer the status: %d\n", status);
        return;
    }

    if (!read)
    {
        return;
    }

    heartbeat++;

    // The question is made every ten seconds, and the answer is written
    // down every minute: the console of the user stays readable, and the
    // device still says that it is alive.
    //
    // The numbers are the ones of the answer that was just read, so the line
    // tells the user what the printer is doing now.
    if (heartbeat % 6 == 1)
    {
        ConsoleInfo.printf("[XTouch][Source] BambuBuddy answered the status of the printer: "
                           "%s, the nozzle is at %.0f degrees\n",
                           xtouch_datasource_state_name(),
                           (double)bambuStatus.nozzle_temper);
    }
}

// The words of a refusal of the instance.
//
// The number of the refusal is turned into words, because a number is
// nothing that a user can do anything about. The words say what the instance
// refused and why, and the name of the command says which command it was.
//
// Returns the words.
static const char *xtouch_datasource_refusal_words(int status, const char *name)
{
    static char words[XTOUCH_COMMAND_REFUSAL_MAX];

    xtouch_refusal_words(words, sizeof(words), status, name);

    return words;
}

// Tells the screen that a command did not go out.
//
// The words are left for the task of the user: the screen belongs to that
// task alone, and this task is the task of the instance.
static void xtouch_datasource_tell_command_refused(const char *words)
{
    if (words == NULL || words[0] == '\0')
    {
        return;
    }

    xtouch_command_result_refused(words);
}

// Asks the API of BambuBuddy to do what the command of the device says.
//
// The command of the device is in the language of the printer: the map turns
// it into the address of the API and into the body of the question.
//
// The answer says whether the command was taken. The answer is given to the
// one that asked for it, and it may not touch the screen: the call is made
// in the task of BambuBuddy.
static void xtouch_datasource_command_now(const XTouchDatasourceCommand *command)
{
    if (command == NULL)
    {
        return;
    }

    bool wentOut = false;
    const char *reason = "";
    char refusal[XTOUCH_COMMAND_REFUSAL_MAX] = "";

    if (!xtouch_datasource_resolve_printer_id())
    {
        ConsoleError.println(F("[XTouch][Source] The printer of BambuBuddy is not known"));
        reason = "THE PRINTER OF THE INSTANCE IS NOT KNOWN.";
    }
    else
    {
        XTouchBambuddyCommand mapped;

        if (!xtouch_bambuddy_command_map(command->request, xtouch_datasource_printerId, &mapped))
        {
            ConsoleError.println(F("[XTouch][Source] The API of BambuBuddy does not know this command"));
            reason = "THE API OF THE INSTANCE DOES NOT KNOW THIS COMMAND.";
        }
        else
        {
            // The address of the instance and its key are taken in one piece:
            // the settings are written while the device is running, and a
            // reader that took the two at two different moments could get the
            // address of one instance and the key of another one.
            char instanceUrl[XTOUCH_INSTANCE_URL_MAX];
            char instanceKey[XTOUCH_INSTANCE_KEY_MAX];

            xtouch_instance_pair_get(instanceUrl, sizeof(instanceUrl),
                                     instanceKey, sizeof(instanceKey));

            String url = String(instanceUrl);

            while (url.endsWith("/"))
            {
                url.remove(url.length() - 1);
            }

            url += mapped.path;

            String &body = xtouch_internet_body();
            int status = 0;

            wentOut = xtouch_http_bambuddy_post(url.c_str(), instanceKey,
                                                mapped.hasBody ? mapped.body : "", body, status);

            if (wentOut)
            {
                ConsoleInfo.printf("[XTouch][Source] The command went out: %s\n", mapped.path);

                // A command went out: the device can do the thing the user
                // asked for, and the words of the last refusal are not true
                // any more.
                xtouch_command_result_forget();
            }
            else
            {
                ConsoleError.printf("[XTouch][Source] The command did not go out: %s (%d)\n",
                                    mapped.path, status);

                // The words name the command that was refused: a refusal that
                // does not name the command is a refusal the user cannot do
                // anything about.
                snprintf(refusal, sizeof(refusal), "%s",
                         xtouch_datasource_refusal_words(status, mapped.name));
            }
        }
    }

    if (command->done != NULL)
    {
        command->done(wentOut);
    }

    if (!wentOut)
    {
        if (refusal[0] != '\0')
        {
            // The user has to know that the command did not go out: a button
            // that changes when nothing happened is a lie.
            //
            // The message is left for the task of the user, and the screen is
            // drawn by that task alone.
            xtouch_datasource_tell_command_refused(refusal);
        }
        else if (reason[0] != '\0')
        {
            xtouch_datasource_tell_command_refused(reason);
        }
    }
}

// ---------------------------------------------------------------------------
// entry points

// The task that asks BambuBuddy for the status of the printer.
//
// The instance of BambuBuddy that is on the internet asks its own printer
// and waits for the answer, and the answer takes twenty seconds and more.
// The question cannot be made from the task of the user interface: the screen
// of the device must go on being drawn while the server is thinking.
//
// The task asks every ten seconds. The answer of the server is slow anyway,
// and a fast question would only make the server slower.
//
// The commands of the user go out through the same task: the memory of the
// chip holds one secure connection, and the question of the status and the
// question of a command cannot be made at the same time.
static void xtouch_datasource_rest_task(void *parameter)
{
    (void)parameter;

    TaskHandle_t self = xTaskGetCurrentTaskHandle();

    for (;;)
    {
        // A command that is waiting goes first: the user is waiting for it,
        // and the status can wait ten seconds more.
        XTouchDatasourceCommand command;

        if (xtouch_datasource_commandQueue != NULL &&
            xQueueReceive(xtouch_datasource_commandQueue, &command, 0) == pdTRUE)
        {
            xtouch_datasource_command_now(&command);
            continue;
        }

        xtouch_datasource_poll_rest();

#ifdef XTOUCH_DEBUG_NET
        // How much of the stack of the task was left after the question.
        //
        // The question of the status makes the handshake of TLS, and the
        // handshake of TLS is the deepest thing this task does: the number
        // says whether the stack is big enough.
        ConsoleError.printf("[TRACE] the stack of the task of BambuBuddy: %u bytes free\n",
                            (unsigned)uxTaskGetStackHighWaterMark(self));
#endif

        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}

// The stack of the task that asks BambuBuddy.
//
// The stack comes out of the memory of the chip: there is no room for it in
// the memory that is always there. The task is made once, when the device
// starts, and it lives as long as the device lives.
//
// Twelve kilobytes. The question of the status makes the handshake of TLS,
// and the handshake of TLS is the deepest thing this task does: the core of
// the chip holds five hundred and twelve bytes of its own on the stack while
// it is handshaking, and the reading of the certificate of the instance adds
// its own room on top of it. Eight kilobytes were not enough: the watchman
// of the stack of the chip said so, and the device stopped with a panic that
// named the task but not the reason.
#define XTOUCH_DATASOURCE_REST_STACK 12288

// Starts the task that asks BambuBuddy for the status.
static void xtouch_datasource_rest_start()
{
    static TaskHandle_t task = NULL;

    if (task != NULL)
    {
        return;
    }

    if (xtouch_datasource_commandQueue == NULL)
    {
        xtouch_datasource_commandQueue = xQueueCreate(XTOUCH_DATASOURCE_COMMAND_QUEUE,
                                                       sizeof(XTouchDatasourceCommand));

        if (xtouch_datasource_commandQueue == NULL)
        {
            ConsoleError.println(F("[XTouch][Source] There is no room for the queue of the commands"));
        }
    }

    if (xTaskCreate(xtouch_datasource_rest_task, "bb_status", XTOUCH_DATASOURCE_REST_STACK,
                    NULL, 1, &task) != pdPASS)
    {
        ConsoleError.println(F("[XTouch][Source] The task of BambuBuddy could not be made"));
        task = NULL;
    }
}

// Sends a command to the printer through the API of BambuBuddy.
//
// The command is written in the language of the printer: the map between the
// two languages lives in its own file.
//
// The answer of the instance takes twenty seconds and more, and the screen of
// the device must go on being drawn while it waits. The command is therefore
// left in a queue, and the task of BambuBuddy takes it when it is free.
//
// The call that says what happened is made in the task of BambuBuddy, so it
// may not touch the screen.
//
// Returns true when the command was left in the queue.
extern "C" bool xtouch_datasource_command_send(const char *request, void (*done)(bool))
{
    if (request == NULL || xtouch_datasource_commandQueue == NULL)
    {
        return false;
    }

    XTouchDatasourceCommand command;

    memset(&command, 0, sizeof(command));

    strncpy(command.request, request, sizeof(command.request) - 1);
    command.done = done;

    return xQueueSend(xtouch_datasource_commandQueue, &command, 0) == pdTRUE;
}

// Connects to the broker and subscribes to the status topic.
//
// The client of the MQTT needs a connection of its own: a client without one
// asks a connection that is not there whether it is open, and the device
// stops with a Guru Meditation. A configuration that is not right must never
// take the device down: the device says what is wrong and goes on.
//
// The lock of the connection is taken here, and it is not waited for.
//
// The certificate of the user is put on the connection, and the text of the
// certificate is given back when the user gives another one. A handshake that
// reads a text that is being given back reads memory that is not there any
// more, and the device stops with a heap that is broken. Every handshake of
// the device is therefore made under that lock.
//
// The lock is not waited for: this is made in the task of the user
// interface, and the screen must go on being drawn. When the room of the
// chip is wanted by something else, the try is made again in five seconds.
static bool xtouch_datasource_connect_locked(void)
{
    uint16_t port = (uint16_t)(xTouchConfig.xTouchBrokerPort > 0 ? xTouchConfig.xTouchBrokerPort : 1883);

    xtouch_datasource_client.setServer(xTouchConfig.xTouchBrokerHost, port);

    if (port == 8883)
    {
        // The bridge of BambuBuddy speaks the same protocol of TLS as the
        // printer does.
        //
        // The connection is made here, and not before the device is awake:
        // see the note on the connection itself.
        if (xtouch_datasource_secure == NULL)
        {
            // The room is asked for with a question that is caught: a `new`
            // that throws takes the device down, and a device that is set up
            // wrong must say what is wrong and go on.
            //
            // The room of the connection of TLS is inside the client, and the
            // memory of the chip is in pieces by now: the room comes from the
            // room of the pieces of TLS when the memory of the chip cannot
            // serve it (see room_allocator.cpp).
            XtouchSecureClient *client = NULL;

            try
            {
                client = new (std::nothrow) XtouchSecureClient();
            }
            catch (...)
            {
                client = NULL;
            }

            if (client == NULL)
            {
                ConsoleError.println(F("[XTouch][Source] There is no room for the secure connection to the broker"));
                return false;
            }

            xtouch_datasource_secure = client;
        }

        xtouch_datasource_secure->setTimeout(10);
        xtouch_datasource_secure->setHandshakeTimeout(15);

        // The bridge is NOT asked to cut the pieces of the records in smaller
        // ones.
        //
        // The report of the bridge is one piece of about nine and a half
        // kilobytes. The bridge does not cut the report when the device asks
        // for small pieces: it CUTS THE REPORT, and the rest of it never
        // comes. The room of the connection of the chip now holds the whole
        // report (see include/mbedtls/esp_config.h), so the bridge is left
        // alone and sends the report whole.
        xtouch_datasource_secure->setSmallPieces(false);

        // The connection is named in the log of the device: when a record of
        // TLS is refused, the log says that it was the connection with the
        // bridge of BambuBuddy.
        xtouch_datasource_secure->setRoomName("the bridge of BambuBuddy");

        // The bridge of BambuBuddy is a printer of the user: it is the
        // printer that the instance of BambuBuddy fronts, and it proves who
        // it is with the certificate of that BambuBuddy. The certificate of
        // the user is used for it, when he gave one.
        xtouch_certificate_apply(*xtouch_datasource_secure, XTOUCH_CERTIFICATE_PRINTER);

        // The certificate of the bridge has the serial of the printer that it
        // fronts in it and not the address of the network. The name that the
        // certificate must have is the serial that the device uses for that
        // printer.
        const char *name = xTouchConfig.xTouchRemoteSerial[0] != '\0'
                               ? xTouchConfig.xTouchRemoteSerial
                               : xTouchConfig.xTouchSerialNumber;

        xtouch_datasource_secure->setVerifyName(name);

        xtouch_datasource_client.setClient(*xtouch_datasource_secure);
    }
    else
    {
        xtouch_datasource_client.setClient(xtouch_datasource_network);
    }

    if (!xtouch_datasource_clientReady)
    {
        // The room of the client is taken once. Every call would take the
        // room again and leave a hole behind it.
        xtouch_datasource_client.setBufferSize(4096);
        xtouch_datasource_clientReady = true;
    }

    xtouch_datasource_client.setCallback(xtouch_datasource_onMessage);

    String clientId = String("XTOUCH-") + String(esp_random());
    if (!xtouch_datasource_client.connect(clientId.c_str(),
                                         xTouchConfig.xTouchBrokerUser,
                                         xTouchConfig.xTouchBrokerPassword))
    {
        // The broker of BambuBuddy may have refused the certificate of the
        // user: the device goes on without it and says so.
        //
        // A broker that is not there at all says nothing about the
        // certificate, and the device must go on using it when the broker
        // comes back.
        if (port == 8883 && xtouch_datasource_secure != NULL)
        {
            // The bridge refused the certificate of the user: the device goes
            // on without it and says so.
            //
            // A bridge that is not there at all says nothing about the
            // certificate, and the device must go on using it when the bridge
            // comes back.
            // A clock that is old or that is not there refuses every
            // certificate of the world, and a refusal that is not a refusal
            // must not be remembered: the bridge would then be said to have
            // refused the certificate of the user for the rest of the time
            // that the device is on.
            if (xtouch_datasource_secure->certificateRefused() && xtouch_clock_is_trusted())
            {
                xtouch_certificate_note_handshake(XTOUCH_CERTIFICATE_PRINTER,
                                                  XTOUCH_CERTIFICATE_SLOT_USER,
                                                  MBEDTLS_ERR_X509_CERT_VERIFY_FAILED);
            }
        }

        if (port == 8883 &&
            !xtouch_certificate_refused(XTOUCH_CERTIFICATE_PRINTER,
                                        XTOUCH_CERTIFICATE_SLOT_USER) &&
            xtouch_certificate_present())
        {
            // The bridge did not take the certificate of the user.
            //
            // The device does not talk to a bridge whose certificate it
            // cannot check: see the rule in certificate_policy.hpp. The user
            // gives the certificate that the bridge has, and the device talks
            // to it.
            xtouch_certificate_set_refused(XTOUCH_CERTIFICATE_PRINTER,
                                           XTOUCH_CERTIFICATE_SLOT_USER, true);

#if XTOUCH_UNCHECKED_TLS_IS_ALLOWED
            // The way of the test bench: the connection is made without
            // checking the certificate. The firmware that ships does not come
            // here.
            ConsoleError.println(F("[XTouch][Source] The broker did not take the certificate; "
                                   "the connection is made without checking it"));

            xtouch_datasource_secure->setInsecure();

            if (xtouch_datasource_client.connect(clientId.c_str(),
                                                 xTouchConfig.xTouchBrokerUser,
                                                 xTouchConfig.xTouchBrokerPassword))
            {
                xtouchDatasourceTalking = true;
                xtouchDatasourceAnswer = 0;

                xtouch_datasource_client.subscribe(xtouch_datasource_topic().c_str());
                ConsoleInfo.printf("[XTouch][Source] Subscribed to %s\n",
                                   xtouch_datasource_topic().c_str());
                return true;
            }
#else
            ConsoleError.println(F("[XTouch][Source] The broker did not take the certificate; "
                                   "the device does not talk to it without a certificate it trusts"));
#endif
        }

        ConsoleError.printf("[XTouch][Source] Broker connection failed: %d\n", xtouch_datasource_client.state());

        // The page of the setup must say the same thing as the device.
        xtouchDatasourceTalking = false;
        xtouchDatasourceAnswer = xtouch_datasource_client.state();

        return false;
    }

    xtouchDatasourceTalking = true;
    xtouchDatasourceAnswer = 0;

    String topic = xtouch_datasource_topic();
    xtouch_datasource_client.subscribe(topic.c_str());

    ConsoleInfo.printf("[XTouch][Source] Subscribed to %s\n", topic.c_str());
    return true;
}

// Connects to the broker, with the lock of the connection.
//
// The lock is taken without waiting: the task of the user interface must go
// on drawing the screen. The try is made again in five seconds when the room
// of the chip is wanted by something else.
static bool xtouch_datasource_connect(void)
{
    if (!xtouch_client_lock_try())
    {
        ConsoleInfo.println(F("[XTouch][Source] The room of the chip is wanted: "
                               "the try at the broker is made later"));
        return false;
    }

    bool connected = xtouch_datasource_connect_locked();

    xtouch_client_lock_give();

    return connected;
}

// The way the status is really read from BambuBuddy.
//
// BambuBuddy is asked over its own API when the user has given the key of
// the instance and has not given a broker to talk to: the key is the way
// into the instance, and the broker is the other way. Asking a broker that
// is not there is a question to nothing, and the device says nothing while
// it waits for an answer that never comes.
//
// The Home Assistant feed has no key and no API: it needs a broker, and a
// feed without a broker is a feed the device cannot read.
static inline bool xtouch_datasource_bambuddy_uses_rest(void)
{
    return xtouch_datasource_uses_bambuddy_rest();
}

static void xtouch_datasource_setup()
{
    if (!xtouch_datasource_is_external())
    {
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBU_CLOUD)
    {
        xtouch_datasource_cloud_setup();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_MQTT ||
        xtouch_datasource_mode() == XTOUCH_DATASOURCE_HA_MQTT)
    {
        if (xtouch_datasource_bambuddy_uses_rest())
        {
            // The user gave the key of the instance and no broker: the
            // instance is asked over its own API.
            ConsoleInfo.println(F("[XTouch][Source] BambuBuddy is asked over its own API"));

            // The room of the reader is taken now, while the memory of the
            // chip is still in one piece: the handshake of TLS takes it in
            // pieces, and a room that is asked for afterwards is not found.
            xtouch_datasource_prepare_reader();

            xtouch_datasource_rest_start();
            return;
        }

        if (xTouchConfig.xTouchBrokerHost[0] == '\0')
        {
            ConsoleError.println(F("[XTouch][Source] No broker host configured"));
            return;
        }

        xtouch_datasource_lastConnect = millis();
        xtouch_datasource_connect();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_REST)
    {
        if (xTouchConfig.xTouchBambuddyUrl[0] == '\0')
        {
            ConsoleError.println(F("[XTouch][Source] No BambuBuddy address configured"));
            return;
        }

        // The room of the reader is taken now, while the memory of the chip
        // is still in one piece: the handshake of TLS takes it in pieces, and
        // a room that is asked for afterwards is not found.
        xtouch_datasource_prepare_reader();

        // The status comes from the task of its own: the question is slow
        // and the screen must not wait for it.
        xtouch_datasource_rest_start();
    }
}

// Gives the source of the status the settings that were just stored.
//
// The address of the instance, the key of the instance, the broker of the
// user and the name of the source may all have changed. The connection that
// is there is a connection to the old source, so it is dropped and made
// again with the new ones.
//
// The device does not start itself again for this: the browser that stored
// the settings is still there, and a device that starts itself again takes
// the answer of the page away with it.
static void xtouch_datasource_apply_settings(void)
{
    // The connection with the broker is dropped.
    //
    // The broker of the user may be another one now, and a connection to the
    // old one is a connection to nothing.
    if (xtouch_datasource_client.connected())
    {
        xtouch_datasource_client.disconnect();
    }

    // The printer of the instance is looked up again: the instance may be
    // another one now.
    xtouch_datasource_printerIdKnown = false;

    // The source is asked again with the settings that were just stored.
    //
    // The task of the API of BambuBuddy asks again by itself: it reads the
    // address and the key of the instance every time it asks.
    xtouch_datasource_setup();
}

static void xtouch_datasource_loop()
{
    if (!xtouch_datasource_is_external())
    {
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBU_CLOUD)
    {
        xtouch_datasource_cloud_loop();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_MQTT ||
        xtouch_datasource_mode() == XTOUCH_DATASOURCE_HA_MQTT)
    {
        if (xtouch_datasource_bambuddy_uses_rest())
        {
            // The status comes from the task of its own: there is nothing to do
            // here but wait for it.
            return;
        }

        if (xTouchConfig.xTouchBrokerHost[0] == '\0')
        {
            // There is no broker to ask. The device does not keep asking an
            // address that is not there: the name of the broker is empty and
            // every question would be a question to nothing. The page of the
            // setup says what is missing, and the device waits for the user.
            return;
        }

        if (!xtouch_datasource_client.connected())
        {
            // The broker is away: the page of the setup must say so.
            xtouchDatasourceTalking = false;

            // The broker is retried every five seconds, so a server that is
            // down does not keep the device busy.
            uint32_t now = millis();
            if (now - xtouch_datasource_lastConnect < 5000)
            {
                return;
            }

            xtouch_datasource_lastConnect = now;
            xtouch_datasource_connect();
            return;
        }

        xtouch_datasource_client.loop();
        return;
    }

    if (xtouch_datasource_mode() == XTOUCH_DATASOURCE_BAMBUDDY_REST)
    {
        // The status comes from the task of its own: there is nothing to do
        // here but wait for it.
        return;
    }
}

#endif
