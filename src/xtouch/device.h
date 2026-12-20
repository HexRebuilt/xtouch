#ifndef _XLCD_DEVICE
#define _XLCD_DEVICE

#include <Arduino.h>
#include "ams_command.hpp"
#include "datasource.h"
#include "objects.h"
#include "objects_command.hpp"
#include "pending_filament.hpp"

#define XTOUCH_DEVICE_CONTROL_MOVE_SPEED_XY 3000
#define XTOUCH_DEVICE_CONTROL_MOVE_SPEED_Z 1500

uint32_t xtouch_device_sequence_id = 0;

String xtouch_device_next_sequence()
{
    xtouch_device_sequence_id++;
    xtouch_device_sequence_id %= (UINT32_MAX - 1);
    return String(xtouch_device_sequence_id);
}

String xtouch_device_print_action(char const *action)
{
    DynamicJsonDocument json(256);
    json["print"]["command"] = action;
    json["print"]["param"] = "";
    json["print"]["sequence_id"] = xtouch_device_next_sequence();

    String result;
    serializeJson(json, result);
    return result;
}

String lastPrintState = "IDLE";
void xtouch_device_set_print_state(String state)
{
    if (state == "IDLE")
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_IDLE;
    else if (state == "RUNNING")
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_RUNNING;
    else if (state == "PAUSE")
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_PAUSED;
    else if (state == "FINISH")
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_FINISHED;
    else if (state == "PREPARE")
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_PREPARE;
    else if (state == "FAILED")
        bambuStatus.print_status = XTOUCH_PRINT_STATUS_FAILED;

    if (lastPrintState != state && xTouchConfig.xTouchWakeOnPrint && state != "IDLE" && state != "FINISH" && state != "FAILED")
    {
        xtouch_screen_wakeUp();
    }

    lastPrintState = state;
}

// Sends a command to the printer.
//
// The answer is whether the command went out. A command that did not go
// out is a command the printer never heard of, and the user has to know
// that: a button that changes when nothing happened is a lie.
bool xtouch_device_publish(String request)
{
    // The printer is reached through the API of BambuBuddy.
    //
    // The command is turned into an address of the API and is asked there.
    // The answer of the instance takes twenty seconds and more, and the
    // screen must go on being drawn while it waits: the command is left in a
    // queue and the task of BambuBuddy asks it later.
    //
    // The answer here says that the command was left in the queue, and not
    // that the printer heard of it. The one that needs the true answer asks
    // for it with the call that is given to the queue.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        return xtouch_datasource_command_send(request.c_str(), NULL);
    }

    // The connection belongs to one task at a time.
    //
    // The task of the try may be in the middle of the handshake right now,
    // and the handshake and the sending of a message both work on the same
    // pieces of memory. So the command goes out only when the connection is
    // free; when it is not, the command did not go out and the user is told
    // so.
    if (!xtouch_mqtt_client_try())
    {
        return false;
    }

    bool sent = xtouch_pubSubClient.publish(xtouch_mqtt_request_topic.c_str(), request.c_str());

#ifdef XTOUCH_MQTT_TRACE
    // What goes out to the printer.
    //
    // The command is the only thing that tells the user that the printer
    // heard of it, so the trace shows what was sent.
    ConsoleInfo.printf("[TRACE] the command goes out: %s\n", request.c_str());
#endif

    xtouch_mqtt_client_give();

    delay(10);
    return sent;
}

void xtouch_device_get_version()
{
    DynamicJsonDocument json(256);
    json["info"]["command"] = "get_version";
    json["info"]["sequence_id"] = xtouch_device_next_sequence();
    String result;
    serializeJson(json, result);
    xtouch_device_publish(result);
}

// Writes the filament profile of one AMS tray. The printer accepts this for
// any slot of any connected AMS unit.
//
// The addressing is built by xtouch_ams_build_filament_setting.
//
// The answer is whether the command went out. The printer is put on hold
// while a browser is on the page of the setup, and a command that is made
// then does not go out: the answer is false and the caller keeps the command
// for the printer (see xtouch_device_flush_pending_filaments).
bool xtouch_device_set_ams_filament(int amsId, int slotId, const char *trayInfoIdx, const char *trayType, const char *trayColor, const char *trayIdName, const char *settingId, int nozzleTempMin, int nozzleTempMax)
{
    char buffer[512];
    String sequence = xtouch_device_next_sequence();

    if (xtouch_ams_build_filament_setting(buffer, sizeof(buffer), sequence.c_str(),
                                          amsId, slotId, trayInfoIdx, trayType, trayColor,
                                          trayIdName, settingId, nozzleTempMin, nozzleTempMax) == 0)
    {
        ConsoleError.println(F("[XTouch][Device] The filament command did not fit"));
        return false;
    }

    return xtouch_device_publish(String(buffer));
}

// Sends the filament commands that the page of the setup kept.
//
// The printer is put on hold while a browser is on the page of the setup, and
// a command of the page cannot go out while the printer is on hold: the
// command is kept (pending_filament.hpp) and it goes out when the printer is
// reached again. The flush is made at the connection that is made after the
// browser is gone, and by the watch of the main loop when the printer is
// talking and a command still waits.
//
// A command that does not go out at the flush is put back at the end of the
// row: nothing is lost, and the next try takes it again.
//
// The answer is the number of the commands that went out.
int xtouch_device_flush_pending_filaments(void)
{
    int sent = 0;

    while (true)
    {
        XTouchAmsFilamentSetting setting;

        if (!xtouch_pending_filament_take(&setting))
        {
            break;
        }

        if (!xtouch_device_set_ams_filament(setting.ams_id, setting.slot_id,
                                            setting.tray_info_idx, setting.tray_type,
                                            setting.tray_color, setting.tray_id_name,
                                            setting.setting_id, setting.nozzle_temp_min,
                                            setting.nozzle_temp_max))
        {
            // The command did not go out: it is kept at the end of the row
            // and the next try takes it again.
            xtouch_pending_filament_put(&setting);
            break;
        }

        sent++;
    }

    if (sent > 0)
    {
        ConsoleInfo.printf("[XTouch][Device] %d kept %s went to the printer\n",
                           sent, sent == 1 ? "command" : "commands");
    }

    return sent;
}

// Publishes the pending filament assignment. The UI fills in
// xTouchAmsFilamentSetting and sends the XTOUCH_COMMAND_AMS_SET_FILAMENT
// message.
void xtouch_device_command_ams_set_filament(void *s, lv_msg_t *m)
{
    XTouchAmsFilamentSetting *setting = &xTouchAmsFilamentSetting;

    xtouch_device_set_ams_filament(setting->ams_id, setting->slot_id, setting->tray_info_idx,
                                   setting->tray_type, setting->tray_color, setting->tray_id_name,
                                   setting->setting_id, setting->nozzle_temp_min, setting->nozzle_temp_max);
}

// Loads a specific AMS slot. The target is the flat tray number
// (ams_id * 4 + slot); the external spool uses the reserved target 255.
void xtouch_device_ams_load_slot(int amsId, int slotId)
{
    char buffer[320];
    String sequence = xtouch_device_next_sequence();

    if (xtouch_ams_build_load_slot(buffer, sizeof(buffer), sequence.c_str(), amsId, slotId) == 0)
    {
        ConsoleError.println(F("[XTouch][Device] The load command did not fit"));
        return;
    }

    xtouch_device_publish(String(buffer));
}

// Loads a specific AMS slot. The UI fills in xTouchAmsSlotTarget and sends the
// XTOUCH_COMMAND_AMS_LOAD_SLOT message.
void xtouch_device_command_ams_load_slot(void *s, lv_msg_t *m)
{
    xtouch_device_ams_load_slot(xTouchAmsSlotTarget.ams_id, xTouchAmsSlotTarget.slot_id);
}

// Skips the objects of the plate that are given.
//
// The ids are the ones of the objects of the plate: the "identify_id" of the
// sliced file, which is the id the printer knows the objects by.
//
// The printer does not take the skip back: what is skipped stays skipped,
// and the change is made when the layer that is being printed is done.
//
// The answer is whether the command went out. A command that did not go out
// is a command the printer never heard of, and the user has to know that.
bool xtouch_device_skip_objects(const int *ids, int count)
{
    char buffer[512];
    String sequence = xtouch_device_next_sequence();

    if (xtouch_objects_build_skip(buffer, sizeof(buffer), sequence.c_str(), ids, count) == 0)
    {
        ConsoleError.println(F("[XTouch][Device] The skip command did not fit"));
        return false;
    }

    return xtouch_device_publish(String(buffer));
}

// The user chose the objects of the plate that are to be skipped.
//
// The objects that are chosen are held by the list of the objects, so the
// command does not have to carry them: it only has to say that the skip is
// wanted.
//
// The panel is told what happened, so it does not tell the user that the
// printer is skipping the objects when the command never left the device.
void xtouch_device_command_skip_objects(void *s, lv_msg_t *m)
{
    (void)s;
    (void)m;

    int ids[XTOUCH_OBJECTS_MAX];
    int count = xtouch_objects_selection(ids, XTOUCH_OBJECTS_MAX);

    if (count <= 0)
    {
        xtouch_objects_report_skip_result(false);
        return;
    }

    // The printer is reached through the API of BambuBuddy.
    //
    // The answer of the instance takes twenty seconds and more, and the
    // screen must go on being drawn while it waits. The answer is left for
    // the panel, which takes it when it is drawn again.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        char buffer[512];
        String sequence = xtouch_device_next_sequence();

        if (xtouch_objects_build_skip(buffer, sizeof(buffer), sequence.c_str(), ids, count) == 0)
        {
            ConsoleError.println(F("[XTouch][Device] The skip command did not fit"));
            xtouch_objects_report_skip_result(false);
            return;
        }

        // The answer of the last command is not the answer of this one.
        xtouch_objects_take_skip_result_late(NULL);

        if (!xtouch_datasource_command_send(buffer, xtouch_objects_set_skip_result_late))
        {
            xtouch_objects_report_skip_result(false);
        }

        return;
    }

    xtouch_objects_report_skip_result(xtouch_device_skip_objects(ids, count));
}

void xtouch_device_pushall()
{
    DynamicJsonDocument json(256);
    json["pushing"]["command"] = "pushall";
    json["pushing"]["version"] = 1;
    json["pushing"]["push_target"] = 1;
    json["pushing"]["sequence_id"] = xtouch_device_next_sequence();
    json["user_id"] = "123456789";

    String result;
    serializeJson(json, result);
    xtouch_device_publish(result);
}

void xtouch_device_set_printing_speed(int lvl)
{
    DynamicJsonDocument json(256);
    json["print"]["command"] = "print_speed";
    json["print"]["sequence_id"] = xtouch_device_next_sequence();
    json["print"]["param"] = String(lvl);

    String result;
    serializeJson(json, result);
    xtouch_device_publish(result);
}

void xtouch_device_gcode_line(String line)
{
    DynamicJsonDocument json(line.length() + 256);
    json["print"]["command"] = "gcode_line";
    json["print"]["sequence_id"] = xtouch_device_next_sequence();
    json["print"]["param"] = line.c_str();
    json["user_id"] = "123456789";

    String result;
    serializeJson(json, result);
    xtouch_device_publish(result);
}

void xtouch_device_move_axis(String axis, double value, int speed)
{
    char cmd[256];
    sprintf(cmd, "M211 S \nM211 X1 Y1 Z1\nM1002 push_ref_mode\nG91 \nG1 %s%0.1f F%d\nM1002 pop_ref_mode\nM211 R\n", axis.c_str(), value, speed);
    xtouch_device_gcode_line(String(cmd));
}

// The light of the chamber is turned on or off.
//
// The state of the light is the one the printer says it is, so the button
// on the screen follows the printer and not the press of the finger. When
// the command cannot go out - the printer is not there - the screen is told
// so, because a light that stays the way it is has to have a reason.
static void xtouch_device_light_set(bool turnOn)
{
    DynamicJsonDocument json(256);
    json["system"]["command"] = "ledctrl";
    json["system"]["led_node"] = "chamber_light";
    json["system"]["sequence_id"] = xtouch_device_next_sequence();

    json["system"]["led_mode"] = turnOn ? "on" : "off";
    json["system"]["led_on_time"] = 500;
    json["system"]["led_off_time"] = 500;
    json["system"]["loop_times"] = 0;
    json["system"]["interval_time"] = 0;
    json["user_id"] = "123456789";

    String result;
    serializeJson(json, result);

    // The printer is reached through the API of BambuBuddy.
    //
    // The command is only left in a queue there: the instance takes twenty
    // seconds and more to answer, and the answer may be a refusal. So the
    // light is **not** set here: the light is the way the printer says it is,
    // and the report of the printer comes with the status. The refusal, if the
    // instance refuses the command, is said on the screen by the task of the
    // instance.
    if (xtouch_datasource_uses_bambuddy_rest())
    {
        xtouch_datasource_command_send(result.c_str(), NULL);
        return;
    }

    if (!xtouch_device_publish(result))
    {
        // The printer is not there. The light stays the way it is.
        XTOUCH_MESSAGE_DATA eventData;
        eventData.data = 0;
        lv_msg_send(XTOUCH_ON_PRINTER_AWAY, &eventData);
        return;
    }

    // The command went out. The light is the way it was asked for, until the
    // printer says otherwise.
    //
    // The state of the light is kept here as well, so a second press asks
    // for the other way round even when the printer has not answered yet.
    bambuStatus.chamberLed = turnOn;

    XTOUCH_MESSAGE_DATA eventData;
    eventData.data = turnOn ? 1 : 0;
    lv_msg_send(XTOUCH_ON_LIGHT_REPORT, &eventData);
}

// The button of the screen: the light goes the other way round.
void xtouch_device_onLightToggleCommand(void *s, lv_msg_t *m)
{
    (void)s;
    (void)m;

    xtouch_device_light_set(!bambuStatus.chamberLed);
}

// The page of the setup: the light goes the way the page asks for.
void xtouch_device_onLightSetCommand(void *s, lv_msg_t *m)
{
    (void)s;

    if (m == NULL || m->payload == NULL)
    {
        return;
    }

    XTOUCH_MESSAGE_DATA *wanted = (XTOUCH_MESSAGE_DATA *)m->payload;

    xtouch_device_light_set(wanted->data != 0);
}

void xtouch_device_onHomeCommand(void *s, lv_msg_t *m)
{
    xtouch_device_gcode_line("G28 \n");
}

void xtouch_device_onLeftCommand(void *s, lv_msg_t *m)
{
    xtouch_device_move_axis("X", controlMode.inc == 10 ? -10 : -1, XTOUCH_DEVICE_CONTROL_MOVE_SPEED_XY);
}

void xtouch_device_onRightCommand(void *s, lv_msg_t *m)
{
    xtouch_device_move_axis("X", controlMode.inc == 10 ? 10 : 1, XTOUCH_DEVICE_CONTROL_MOVE_SPEED_XY);
}

void xtouch_device_onUpCommand(void *s, lv_msg_t *m)
{
    String axis = controlMode.axis == ControlAxisXY ? "Y" : "Z";
    int multiplier = axis == "Y" ? 1 : -1;
    xtouch_device_move_axis(axis, controlMode.inc == 10 ? 10 * multiplier : 1 * multiplier, axis == "Y" ? XTOUCH_DEVICE_CONTROL_MOVE_SPEED_XY : XTOUCH_DEVICE_CONTROL_MOVE_SPEED_Z);
}

void xtouch_device_onDownCommand(void *s, lv_msg_t *m)
{
    String axis = controlMode.axis == ControlAxisXY ? "Y" : "Z";
    int multiplier = axis == "Y" ? -1 : 1;
    xtouch_device_move_axis(axis, controlMode.inc == 10 ? 10 * multiplier : 1 * multiplier, axis == "Y" ? XTOUCH_DEVICE_CONTROL_MOVE_SPEED_XY : XTOUCH_DEVICE_CONTROL_MOVE_SPEED_Z);
}

void xtouch_device_onBedTargetTempCommand(void *s, lv_msg_t *m)
{
    bambuStatus.bed_target_temper = controlMode.target_bed_temper;
    xtouch_device_gcode_line("M140 S" + String(controlMode.target_bed_temper) + "\n");
    xtouch_device_pushall();
}

void xtouch_device_onNozzleTargetCommand(void *s, lv_msg_t *m)
{
    bambuStatus.nozzle_target_temper = controlMode.target_nozzle_temper;
    xtouch_device_gcode_line("M104 S" + String(controlMode.target_nozzle_temper) + "\n");
    xtouch_device_pushall();
}

void xtouch_device_onPartSpeedCommand(void *s, lv_msg_t *m)
{
    xtouch_device_gcode_line("M106 P1 S" + String(bambuStatus.cooling_fan_speed) + " \n");
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onAuxSpeedCommand(void *s, lv_msg_t *m)
{
    xtouch_device_gcode_line("M106 P2 S" + String(bambuStatus.big_fan1_speed) + "\n");
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onChamberSpeedCommand(void *s, lv_msg_t *m)
{
    xtouch_device_gcode_line("M106 P3 S" + String(bambuStatus.big_fan2_speed) + "\n");
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onPrintSpeedCommand(void *s, lv_msg_t *m)
{
    xtouch_device_set_printing_speed(bambuStatus.printing_speed_lvl);
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onIncSwitchCommand(void *s, lv_msg_t *m)
{
    controlMode.inc = controlMode.inc == 1 ? 10 : 1;
}

void xtouch_device_onStopCommand(void *s, lv_msg_t *m)
{
    xtouch_device_publish(xtouch_device_print_action("stop"));
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onPauseCommand(void *s, lv_msg_t *m)
{
    xtouch_device_publish(xtouch_device_print_action("pause"));
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onResumeCommand(void *s, lv_msg_t *m)
{
    xtouch_device_publish(xtouch_device_print_action("resume"));
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onNozzleUp(void *s, lv_msg_t *m)
{
    xtouch_device_gcode_line("M83 \nG0 E-10.0 F900\n");
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onNozzleDown(void *s, lv_msg_t *m)
{
    xtouch_device_gcode_line("M83 \nG0 E10.0 F900\n");
    delay(10);
    xtouch_device_pushall();
}

void xtouch_device_onLoadFilament(void *s, lv_msg_t *m)
{
    if (xtouch_can_load_filament())
    {
        xtouch_device_gcode_line("M620 S254\nM106 S255\nM104 S250\nM17 S\nM17 X0.5 Y0.5\nG91\nG1 Y-5 F1200\nG1 Z3\nG90\nG28 X\nM17 R\nG1 X70 F21000\nG1 Y245\nG1 Y265 F3000\nG4\nM106 S0\nM109 S250\nG1 X90\nG1 Y255\nG1 X120\nG1 X20 Y50 F21000\nG1 Y-3\nT254\nG1 X54\nG1 Y265\nG92 E0\nG1 E40 F180\nG4\nM104 S0\nG1 X70 F15000\nG1 X76\nG1 X65\nG1 X76\nG1 X65\nG1 X90 F3000\nG1 Y255\nG1 X100\nG1 Y265\nG1 X70 F10000\nG1 X100 F5000\nG1 X70 F10000\nG1 X100 F5000\nG1 X165 F12000\nG1 Y245\nG1 X70\nG1 Y265 F3000\nG91\nG1 Z-3 F1200\nG90\nM621 S254\n\n");
    }
}

void xtouch_device_onUnloadFilament(void *s, lv_msg_t *m)
{
    if (xtouch_bblp_is_x1Series() && !bambuStatus.ams_support_virtual_tray)
    {

        DynamicJsonDocument json(256);
        json["print"]["command"] = "gcode_file";
        json["print"]["param"] = "/usr/etc/print/filament_unload.gcode";
        json["print"]["sequence_id"] = xtouch_device_next_sequence();
        String result;
        serializeJson(json, result);
        xtouch_device_publish(result);
    }
    else if (xtouch_bblp_is_p1Series() || (xtouch_bblp_is_x1Series() && bambuStatus.ams_support_virtual_tray))
    {
        xtouch_device_gcode_line("M620 S255\nM106 P1 S255\nM104 S250\nM17 S\nM17 X0.5 Y0.5\nG91\nG1 Y-5 F3000\nG1 Z3 F1200\nG90\nG28 X\nM17 R\nG1 X70 F21000\nG1 Y245\nG1 Y265 F3000\nG4\nM106 P1 S0\nM109 S250\nG1 X90 F3000\nG1 Y255 F4000\nG1 X100 F5000\nG1 X120 F21000\nG1 X20 Y50\nG1 Y-3\nT255\nG4\nM104 S0\nG1 X70 F3000\n\nG91\nG1 Z-3 F1200\nG90\nM621 S255\n\n");
    }
    else
    {
        DynamicJsonDocument json(256);
        json["print"]["command"] = "unload_filament";
        json["print"]["sequence_id"] = xtouch_device_next_sequence();
        String result;
        serializeJson(json, result);
        xtouch_device_publish(result);
    }
}

void xtouch_device_command_ams_control(void *s, lv_msg_t *m)
{
    const char *action = (const char *)m->payload;

    if (
        strcmp(action, "resume") == 0 ||
        strcmp(action, "reset") == 0 ||
        strcmp(action, "pause") == 0 ||
        strcmp(action, "done") == 0)
    {
        DynamicJsonDocument json(256);
        json["print"]["command"] = "ams_control";
        json["print"]["sequence_id"] = xtouch_device_next_sequence();
        json["print"]["param"] = action;
        String result;
        serializeJson(json, result);
        xtouch_device_publish(result);
    }
}

void xtouch_device_command_clean_print_error(void *s, lv_msg_t *m)
{

    if (m->payload != NULL)
    {
        const ClearErrorMessage *message = static_cast<const ClearErrorMessage *>(m->payload);

        DynamicJsonDocument json(256);
        json["print"]["command"] = "clean_print_error";
        json["print"]["sequence_id"] = xtouch_device_next_sequence();
        json["print"]["subtask_id"] = message->subtask_id;
        json["print"]["print_error"] = message->print_error;
        String result;
        serializeJson(json, result);
        xtouch_device_publish(result);
    }
}

// void xtouch_device_command_getPaCalibration()
// {

//     Serial.println("getPaCalibration");
//     DynamicJsonDocument doc(1024);
//     doc["print"]["command"] = "extrusion_cali_get";
//     doc["print"]["sequence_id"] = "456";
//     doc["print"]["filament_id"] = "";
//     doc["print"]["nozzle_diameter"] = "0.4";

//     // {"print":{"command":"extrusion_cali_get","filament_id":"","nozzle_diameter":"0.4","sequence_id":"20313","filaments":[],"reason":"success","result":"success"}}
//     String result;
//     serializeJson(doc, result);
//     xtouch_device_publish(result);
// }

#endif