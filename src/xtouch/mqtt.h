#ifndef _XLCD_MQTT
#define _XLCD_MQTT

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "ui/ui_msgs.h"
#include "ui/ui_loaders.h"
#include "types.h"
#include "autogrowstream.h"
#include "bbl-certs.h"
#include "provisioning.h"
#include "heap.h"
#include "objects.h"
#include "mqtt_filter.hpp"
// #include "xtouch/ams-status.hpp"

WiFiClientSecure xtouch_wiFiClientSecure;
PubSubClient xtouch_pubSubClient(xtouch_wiFiClientSecure);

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
static SemaphoreHandle_t xtouch_mqtt_client_mutex = NULL;

// Takes the lock of the connection to the printer, without waiting.
//
// The task of the user interface does not wait for the lock: when the task
// of the try is at the printer, the messages of the printer wait for a
// moment and the screen keeps answering.
//
// The lock can be taken again by the task that has it: the task of the try
// makes the connection and then sends the commands of the start through the
// same connection, and that must not wait for itself.
//
// Returns true when the lock was taken.
static bool xtouch_mqtt_client_try(void)
{
    if (xtouch_mqtt_client_mutex == NULL)
    {
        return true;
    }

    return xSemaphoreTakeRecursive(xtouch_mqtt_client_mutex, 0) == pdTRUE;
}

// Gives the lock of the connection to the printer back.
static void xtouch_mqtt_client_give(void)
{
    if (xtouch_mqtt_client_mutex != NULL)
    {
        xSemaphoreGiveRecursive(xtouch_mqtt_client_mutex);
    }
}

// Takes the lock of the connection to the printer and waits for it.
//
// Only the task of the try waits: the connection itself is made there, and
// nothing else may touch the connection while it is made.
static void xtouch_mqtt_client_wait(void)
{
    if (xtouch_mqtt_client_mutex != NULL)
    {
        xSemaphoreTakeRecursive(xtouch_mqtt_client_mutex, portMAX_DELAY);
    }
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
#define XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT 15
#define XTOUCH_MQTT_SERVER_JSON_PARSE_SIZE 8192

// The room of the document that reads the message of the printer.
//
// The message of the printer is seven kilobytes and more, and the device
// reads a handful of keys out of it. The filter below keeps those keys and
// leaves the rest of the message alone, so the document stays small.
//
// The document is made once, when the device starts: the memory of the chip
// is in one piece then. A document that is made for every message leaves a
// hole behind every time it is given back, and a hole is where the memory
// of the printer goes to die.
#define XTOUCH_MQTT_DOCUMENT_ROOM 8192

// The room of the filter. The filter holds every key the device reads, so
// it has to be big enough for all of them: a filter that does not fit keeps
// things it should not and drops things it should keep.
#define XTOUCH_MQTT_FILTER_ROOM 2048

/* ---------------------------------------------- */
bool xtouch_mqtt_firstConnectionDone = false;
unsigned long long xtouch_mqtt_lastPushStatus = 0;

// How long the device waits before it tries the printer again.
//
// The device does not give up on the printer and does not restart itself
// when the printer does not answer: the page of the setup has to stay
// reachable, and a printer that is switched off comes back on its own.
#define XTOUCH_MQTT_RETRY 10000

// When the next try at the printer may be made.
static uint32_t xtouch_mqtt_nextTry = 0;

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

XtouchAutoGrowBufferStream stream;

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
    if ((millis() - xtouch_mqtt_lastPushStatus) > (XTOUCH_MQTT_SERVER_PUSH_STATUS_TIMEOUT * 1000))
    {
        Serial.println(F("[XTouch][MQTT] Force Reconnect after no Push Status for 30s"));
        xtouch_pubSubClient.disconnect();
    }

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
    // what keeps them out of it at the same time.
    if (xtouch_mqtt_client_mutex == NULL)
    {
        xtouch_mqtt_client_mutex = xSemaphoreCreateRecursiveMutex();

        if (xtouch_mqtt_client_mutex == NULL)
        {
            ConsoleError.println(F("[XTouch][MQTT] The lock of the connection to the printer could not be made"));
        }
    }

    xtouch_mqtt_build_filter();

    if (xtouch_mqtt_document == NULL)
    {
        xtouch_mqtt_document = new DynamicJsonDocument(XTOUCH_MQTT_DOCUMENT_ROOM);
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

    for (int attempt = 0; attempt < 3; attempt++)
    {
        if (xtouch_mqtt_document == NULL || xtouch_mqtt_document->capacity() < xtouch_mqtt_documentRoom)
        {
            delete xtouch_mqtt_document;
            xtouch_mqtt_document = new DynamicJsonDocument(xtouch_mqtt_documentRoom);
        }

        // The message is read as it is: a reader that may change the
        // message would leave a message that is not a message behind.
        auto deserializeError = deserializeJson(*xtouch_mqtt_document, payload, length,
                                                DeserializationOption::Filter(*xtouch_mqtt_filter));

        if (!deserializeError)
        {
#ifdef XTOUCH_MQTT_TRACE
            ConsoleError.printf("[TRACE] parsed room=%u used=%u print=%d command=%d ams=%d\n",
                                (unsigned)xtouch_mqtt_document->capacity(),
                                (unsigned)xtouch_mqtt_document->memoryUsage(),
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

void xtouch_pubSubClient_streamCallback(char *topic, byte *payload, unsigned int length)
{
    // A message that does not fit in the memory of the chip is thrown away.
    //
    // The message would have a hole in it, and a message with a hole in it
    // looks like a message and says something that is not true. The printer
    // sends the next one in a moment anyway.
    if (stream.overflowed())
    {
        ConsoleError.printf("[XTouch][MQTT] The message of the printer does not fit in the memory "
                            "(%d bytes, %d bytes free, %d in one piece)\n",
                            (int)stream.current_length(), (int)ESP.getFreeHeap(),
                            (int)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
        stream.flush();
        return;
    }

    xtouch_mqtt_parseMessage((const uint8_t *)stream.get_buffer(), stream.current_length());

    stream.flush();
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
    // The portal has its room since the start of the device, so the two of
    // them fit in the memory of the chip at the same time: the page of the
    // setup and the printer talk at the same time, and neither of them has
    // to wait for the other.
    //
    // The only thing that waits is the try itself while a browser is on the
    // page: the handshake of TLS wants room that the page is using at that
    // moment. The check is made before the try, in the loop below.

    // The connection belongs to this task until it is done.
    //
    // The task of the user interface reads the messages of the printer and
    // sends the commands to it, and it may not do that while the handshake
    // is being made: the handshake and the reading of a message both work
    // on the same pieces of memory, and two tasks in them at the same time
    // break the connection in ways that nobody can explain.
    xtouch_mqtt_client_wait();

    String clientId = "XTOUCH-CLIENT-" + String(xtouch_mqtt_generateRandomKey(16));

    xtouch_heap_trace("the printer is asked for");

    if (xtouch_pubSubClient.connect(clientId.c_str(), "bblp", xTouchConfig.xTouchAccessCode))
    {
        ConsoleInfo.println(F("[XTouch][MQTT] ---- CONNECTED ----"));

        // The way to the printer may not take half a minute.
        //
        // The library of the MQTT connects without a time of its own, so the
        // device would wait thirty seconds every time the printer is not there.
        // The time is given to the socket here, where the socket is open. The
        // core of the chip complains in its log when it is given to a socket
        // that is not there yet.
        //
        // Ten seconds is long enough for a network that is weak or busy: the
        // reports of the printer are big, and a radio that is far from the
        // access point needs seconds for them. A printer that is not there is
        // found out in the background anyway, and the wait is made in the
        // background as well.
        xtouch_wiFiClientSecure.setTimeout(10);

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
        xtouch_mqtt_lastPushStatus = millis();

        // The screen comes up in the task of the user interface.
        xtouch_mqtt_ready = true;
        xtouch_mqtt_away = false;

        xtouch_mqtt_client_give();

        return true;
    }

    ConsoleError.printf("[XTouch][MQTT] ---- CONNECTION FAIL ----: %d\n", xtouch_pubSubClient.state());

    // The room of the handshake is given back.
    //
    // The try that fails keeps the buffers of the handshake in the memory of
    // the chip: thirty-two kilobytes that the page of the setup and the rest
    // of the device cannot do without. The printer is not there, so its room
    // is of no use to it.
    xtouch_wiFiClientSecure.stop();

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

    xtouch_mqtt_client_give();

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

        xtouch_mqtt_connect();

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
// The stack of the task is five kilobytes. It is made after the network of
// the user is up, not before: the connection of the printer wants two pieces
// of sixteen kilobytes in one piece each, and the stack of the task would
// take a piece of the room that the connection needs. The pieces of the
// network are small enough for the stack.
//
// Five kilobytes are enough: the task does the handshake of the printer and
// nothing else, and the handshake of a printer that is watched over the
// network of the user was made with four kilobytes in the firmware of
// before.
void xtouch_mqtt_task_start()
{
    if (xtouch_mqtt_connectTask != NULL)
    {
        return;
    }

    xtouch_heap_trace("before the task of the printer");

    if (xTaskCreate(xtouch_mqtt_connect_task, "mqtt_connect", 5120, NULL, 1, &xtouch_mqtt_connectTask) != pdPASS)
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

    xtouch_wiFiClientSecure.flush();
    xtouch_wiFiClientSecure.stop();

    xtouch_wiFiClientSecure.setInsecure();

    // The try at the printer does not wait long.
    //
    // A printer that is switched off must not hold the device up: the
    // screen has to keep running and the page of the setup has to stay
    // reachable. The handshake of TLS is made in the background, so a long
    // wait only delays the next try.
    //
    // Fifteen seconds is long enough for a network that is weak or busy: the
    // printer and the device may be far from the access point, and the
    // certificate of the printer has to come over the network in one piece.
    xtouch_wiFiClientSecure.setHandshakeTimeout(15);
    xtouch_pubSubClient.setSocketTimeout(15);

    xtouch_pubSubClient.setServer(xtouch_mqtt_printer_host(), 8883);
    xtouch_pubSubClient.setBufferSize(2048); // 2KB for mqtt message JWT output
    xtouch_pubSubClient.setStream(stream);
    xtouch_pubSubClient.setCallback(xtouch_pubSubClient_streamCallback);
    xtouch_pubSubClient.setKeepAlive(10);

    // The task of the try is made now, after the network of the user is up.
    //
    // The stack of the task is six kilobytes, and the connection of the
    // printer wants two pieces of sixteen kilobytes in one piece each. The
    // stack would take a piece of the room that the connection needs, so it
    // is made here, where the memory of the chip is already in pieces that
    // are small enough for it.
    if (xtouch_mqtt_printer_ready())
    {
        xtouch_mqtt_task_start();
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

    xtouch_pubSubClient.loop();

#ifdef XTOUCH_MQTT_TRACE
    {
        static uint32_t lastTrace = 0;
        if ((int32_t)(millis() - lastTrace) > 2000)
        {
            lastTrace = millis();
            ConsoleError.printf("[TRACE] mqtt connected=%d available=%d streamLen=%u topic=%s\n",
                                (int)xtouch_pubSubClient.connected(),
                                (int)xtouch_wiFiClientSecure.available(),
                                (unsigned)stream.current_length(),
                                xtouch_mqtt_report_topic.c_str());
        }
    }
#endif

    if (!xtouch_pubSubClient.connected())
    {
        // The printer is away. The device waits a moment and tries again,
        // so the rest of the device keeps working in the meantime: the
        // screen, the page of the setup and the other sources of the
        // status.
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